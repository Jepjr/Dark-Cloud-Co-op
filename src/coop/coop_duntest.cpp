// coop-dungeonsuite: the dungeon interaction suite's driver (qa\tests\x-dungeon-suite.ps1). A test hook only: nothing here runs
// without DC_COOP_DUNTEST, set alike on both copies, and it runs from the link's tick (NetplayTestTick; NetplayTestFloorApart
// apart), so linked copies do the same on the same tick.
//
// DC_COOP_DUNTEST=<object>: at press-clock tick DC_COOP_DUNTEST_AT (DC_COOP_MENUPRESS's clock, default 20) the player
// DC_COOP_DUNTEST_WHO (1 to 6, default 2; coop-sixlintdown: players 3-6 too, their own body) is put where its Cross or Square uses the object; the test's own presses
// (DC_COOP_MENUPRESS) then use it, so the game's input paths do the rest. Objects:
//   small, large, trapped, mimic, map, crystal  the closed chest nearest the player (a large one for large and trapped,
//        trapped: trap DC_COOP_DUNTEST_TRAP, default 1; mimic: the chest made a mimic of the first monster still asleep;
//        map, crystal: a small chest whose item becomes the map or the magic crystal), the user on its event point;
//        coop-fixload: DC_COOP_DUNTEST_ITEM=N puts item N in a small, large or trapped chest (else the floor's own: on a
//        fixed fixture floor the nearest small chest held a key item, whose message is both players', every run)
//   atla      the Atla ball nearest the player still on the floor
//   gold      50 gold at the user's feet;  item  a Bread at the user's feet;  gatekey  the floor's gate key at the user's feet
//   lock      the floor's gate key in the party's pack, the user on the gate's lock (gatekey_N)
//   gate      the gate's lock opened (as its key does), the user on the gate's way out (out_N)
//   trap      a trap circle of kind DC_COOP_DUNTEST_TRAP (default 6, money down) under the user
//   spring    the user in the floor's healing zone, both players' water at 10
//   break     coop-itemprompt: the user's weapon worn to nothing and worn once more, so it breaks (the user's own wear path:
//             retail's BattleSubWeaponDmg for player 1, coop_combat's PartnerWeaponWear for player 2)
//   event:<prefix>  the user on the first event whose name starts with prefix
// DC_COOP_DUNTEST_BOTH=1: the other player is put on the same spot one tick later (two at one chest).
// coop-chestcam: DC_COOP_DUNTEST_APART=N: instead, N ticks into play apart, the copy of player _WHO puts its own player on the object.
// coop-pickup: DC_COOP_DUNTEST_DOWN=1 (gold, item, gatekey, steal): the other player is knocked down as the drop falls.
// coop-stealback: steal  a Bread (or DC_COOP_DUNTEST_ITEM) stolen by the user off a monster 30 units ahead of it (StealSet, the
//           steal hit's own call, with the user's member as the hitter): it rises and flies home to the user.
// DC_COOP_DUNTEST_AGAIN=N (coop-actorswap): at press clock N the same player is put at the same kind of object again, the
// nearest still unused (a second small chest after the first), "duntest: again pN at <object>: placed".
// coop-farcull2: DC_COOP_DUNTEST_SPARKS=1: as the user is placed, a hit lands on its spot (a monster's hit point, as retail's
// MonsterDamage marks one): its spark (HitMark[15]), point mark (HitPointMark[15]) and a thunder burst (CWeaponElFx[3]), on both copies
// on that tick, "duntest: a hit's sparks at (x y z)".
// coop-chestfix: DC_COOP_DUNTEST_POISON=1: the user is poisoned as it is placed (a bat's bite), so its poison's bites (every 180
// ticks) fall inside a presentation that lasts longer (Jep's rule: the opener takes no damage until control comes back).
// coop-fixplace: for an event slot (lock, gate, lockmsg, event:) the user goes where the floor holds them and the game's own
// searches find that slot, worked out from the event and the floor's polygons: its point, then 8 ways at 0.5 and 0.85 of its
// reach, the first with ground within 8 of the point's height (GatherPolys, GetFootPoly: the dungeon walk's own) from which
// SearchDataSlotPos (player 1's Square, the gate's Cross: 3D, the reach) and SearchDataSlotPos2 (her Cross: 2D, 40 up or
// down) both find the slot ("duntest: pN at event ...: spot ..."), and player 1's camera is snapped onto him there: his walk
// collides with the parts of the cells DrawMap lays out near the camera, so put far from where the camera was he stood on
// nothing and fell through until it caught up (y -66 by clock 38 on a fixture placed at clock 1: train 29, seeds 1, 3, 4, 5;
// the long path, placed at clock 20, fell too but the Square's 40 of height still found the lock). None: "...: no spot ..."
// (the test fails). 12 ticks on, once: "...: kept" or "...: FAIL ..." (the user fell, or the game no longer finds the slot).
// DC_COOP_MUTATE=placeraw: the point, as before: no camera snap, nothing checked.
// DC_COOP_DUNTEST_ALSO=<object>: coop-chestbeside: the other player is put at an object of its own one tick later (an Atla for
// him while she is at a chest), its own presses then using it. DC_COOP_DUNTEST_ALSO_AT=<press clock> (coop-tripwires2): not before then.
// Lines, all on stderr: once per floor "duntest: floor ..." (what the floor holds: the suite's catalogue) and
// "duntest: events: ..."; "duntest: put pN on <object> ..." at the placement; then each link tick on a floor at which any of
// its values changes (and every 120 ticks) "duntest: tick L clock C task K ...", the values the test compares.

#include "coop/game_ns.hpp"
#include "coop/coop_actor.hpp" // coop-six: OtherOf
#include "coop/coop.hpp"
#include "coop/coop_zonechara.hpp" // coop-entrance: ZoneTestPending
#include "coop/netplay.hpp"

#include <algorithm> // coop-tripwires2: std::max
#include <SDL3/SDL.h>
#include <libvu0.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <string>

#include "btactstatus.hpp"
#include "btitem.hpp"
#include "btmisc.hpp"
#include "camerafollow.hpp" // coop-fixplace: the camera snapped onto player 1
#include "character.hpp"
#include "collision.hpp" // coop-fixplace: GetFootPoly
#include "dngstatusdata.hpp"
#include "dun/gameloop.hpp"
#include "app/gameloop.hpp"
#include "dungeoneventdata.hpp"
#include "dungeoneventman.hpp"
#include "dungeonmap.hpp"
#include "frame.hpp"
#include "itemdata.hpp"
#include "weaponelement.hpp" // coop-pt1111b: CWeaponElement
#include "hitmark.hpp"       // coop-farcull2: a hit's spark and point mark
#include "editmapscript.hpp" // coop-pt1111b: the town's mode (GameMode)
#include "dataread.hpp"      // coop-chestworld: read_buffer
#include "mainitemmodel.hpp" // coop-chestworld: activeItem
#include "main.hpp"
#include "savedata.hpp" // coop-atlaparts: SaveData
#include "mathutil.hpp"
#include "monstorunit.hpp"
#include "randomitem.hpp"
#include "userstatus.hpp"
#include "dngmessageman.hpp"
#include "menu_save.hpp" // BattleSubWeaponDmg
#include "sysmes.hpp"

#include "coop/coop_camera.hpp" // coop-fx51d: FloorIntro
#include "coop/coop_combat.hpp" // coop-itemprompt: PartnerWeaponWear
#include "coop/coop_core.hpp"
#include "coop/coop_duntest.hpp"
#include "coop/coop_fullmenu.hpp" // coop-chestworld: FullMenuOpenFor
#include "coop/coop_interact.hpp"
#include "coop/coop_inventory.hpp"
#include "coop/coop_prompt.hpp" // coop-atlaswap: PromptTradeForTest
#include "coop/coop_player.hpp" // R3 S9c: ResidentPlayer
#include "coop/coop_worlds.hpp"
#include "editpartsinfo.hpp" // coop-r265: the Georama board (a test hook)
#include "memcard.hpp"       // coop-r265: BtEditPartsInfo, MenuAtoraSel
#include "savedata.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL
#include "coop/coop_members.hpp" // G2 round 3: BodyMember

namespace dc::game {
extern CWeaponElement CWeaponElFx[4]; // coop-pt1111b: a thunder hit's effect (gameloop.cpp)
extern s32 gameTask;
extern s32 mode;
extern s32 itemNowSel;                             // coop-chestworld: the quick slot in hand (gameloop.cpp)
void       BtSetActiveItemModel(unsigned int *pack); // coop-chestworld: the quick slots' models (btitem.cpp)

void PortRandSetState(unsigned int state); // port/src/runtime.cpp
extern int SystemMesNo; // sysmes.cpp
} // namespace dc::game

namespace coop {

namespace {

struct DunTest {
    std::string object;
    int         who = 2;
    int         at = 20;
    bool        both = false;
    int         box = -1;    // the chosen chest (its boxes[] index) or Atla ball
    int         event = -1;  // its map event (events[]) or event slot (NowEventMan)
    int         item = -1;   // the item the test counts in each bag
    float       spot[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    std::string last;
    std::int64_t last_tick = 0;
    std::string object_now;        // the object's own part of the state (State)
    std::string object_first;      // ... at the first line after the placement
    int          placed_floor = -1; // the floor of the placement
    std::int64_t decided = -1;      // the link tick its state first changed (DC_COOP_DUNTEST_QUIT)
    // coop-fixplace: the event slot the user has to be at (lock, gate, event:), the spot taken, and the press clock's tick of
    // the one check that the user is still there (Kept)
    CDungeonEventData *target = nullptr;
    float              target_at[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    std::int64_t       check = -1;
    // coop-atlaswap: DC_COOP_DUNTEST_SWAP: the members the swap gives the player and the partner, and whether it has been made
    int  swap_player = -1;
    int  swap_partner = -1;
};

DunTest g_test;
COOP_LOCAL(g_test, "a test's hook or line (this copy's)");

// coop-duntestonce: the driver's steps and counts that make a game write in the lockstep (a placement, a gate, a hold, an item), in the
// state set: every copy of a lockstep must take each step on one tick, so a copy joining by catch-up takes them with the host's state.
// Kept per copy (as statics), a joiner started them afresh: player 2 joining late on a floor fired descend's ready step again at its
// first lockstep tick and put player 1 on the gate on its copy alone (OUT OF SYNC at 180); DUNTEST_ONCE's put, the placement's put
// on a new floor line, the ON_GATE hold and REVIVE alike. DC_COOP_MUTATE=duntest_steps_local (twin): each copy's own, as before.
struct DunSteps {
    int  on_floor = -1; // Descend: the floor counted, its ticks of play, apart then, its gate steps fired
    int  ticks = 0;
    bool was_apart = false;
    bool ready_fired = false;
    bool then_done = false;
    bool put_once = false;
    int  peer_fired = -1;
    int  heard_fired = -1;
    int  heard_floor = -1;
    int  heard_tick = 0;
    int  floor = -1; // the placement: its floor line, the user put, the swap made, the other's tick (both, also)
    bool put = false;
    bool swapped = false;
    int  second = -1;
    int  other_at = -1;
    bool revived = false; // PlayerOneItems' revive
    int  seen_epoch = -1; // DC_COOP_DUNTEST_EACH_EPOCH
    int  again = 0;
    float on_gate_user[4] = {}; // (coop-samevote: DC_COOP_DUNTEST_ON_GATE's places, held till the gate is taken)
    float on_gate_near[4] = {};
    bool  on_gate_held = false;
};

DunSteps g_steps;
COOP_SHARED(g_steps);

// A driver on one copy alone (its row gives DC_COOP_DUNTEST to that copy only, DC_COOP_DUNTEST_STEPS=own beside it: forcefloor's apart
// descend) takes steps no other copy takes: they are that copy's own, the shared block left as every other copy keeps it (in the set,
// its steps made it differ: OUT OF SYNC at 120, the duntestonce landing).
DunSteps &Steps() {
    COOP_LOCAL_FN(test) static DunSteps own;
    static const bool one_copy = TestEnvIs("DC_COOP_DUNTEST_STEPS", "own");

    return one_copy || Mutated("duntest_steps_local") ? own : g_steps;
}

// The driver's other player (DC_COOP_DUNTEST_WHO names the user, players 1-6): player 2 beside player 1's run, else player 1; in a group
// without player 1 (R3 S9c, Jep: the host-less group's own gate, DC_COOP_DUNTEST_THEN) the lowest other player of the group.
// (coop-sixlintdown: the user any player; it was the pair's other, 1 or 2)
int Other() {
    if (g_test.who != 1 && NetplayGroupResident() >= 2) {
        for (int p = 2; p <= kMaxPlayers; p++) {
            if (p != g_test.who && NetplaySeatPlays(coop::PlayerFromWire(p))) {
                return p;
            }
        }
    }
    return g_test.who == 1 ? coop::BesidePlayer().n() : 1; // (B seat runs: player 1's other is BesidePlayer, any player 2-6; coop-onepath S5: was the pair partner)
}

// R3 S9c (Jep): the player whose member the game's globals hold on this copy (player 1, or the leader of a group without him on a floor):
// its place is the game's player's, every other player's its body's. It was player 1 alone: the host-less group's leader was put by its
// hidden body, the game's player left where it stood.
static bool InGlobals(int who) {
    const int resident = ResidentPlayer();

    return who == (resident >= 1 ? resident : 1);
}

// (coop-sixlintdown: player 1 the game's own, players 2-6 their own body)
float *UserPos(int who) {
    return InGlobals(who) ? CharaMain.pos : g_bodies[PlayerSlot(std::clamp(who, 2, (int) kMaxPlayers))].pos;
}

// The pair's body the driver waits on (R3 S9c): the user's or the other's, whichever is not the game's player.
static int PairBodyPlayer() {
    return InGlobals(g_test.who) ? Other() : g_test.who;
}

void PutAt(int who, const float *at) {
    BodyScope body(PlayerSlot(std::clamp(who, 1, (int) kMaxPlayers)));

    if (InGlobals(who)) {
        float to[4] = {at[0], at[1], at[2], 1.0f};

        CharaMain.SetPosition(to);
        sceVu0CopyVector(CharaMain.pos, to);
    } else if (CurBody().chara != nullptr) {
        for (int axis : {0, 1, 2}) {
            CurBody().pos[axis] = at[axis];
        }

        CurBody().chara->frame->SetPosition(CurBody().pos);
        PartnerCameraClearAtCut(); // coop-dungeonreds: her camera cut there starts clear, as a load's
    }
}

int Count(const ITEM_PACK &pack, int item) {
    int n = 0;

    for (int i = 0; item >= 0 && i < 103; i++) {
        n += pack.item[i] == item ? 1 : 0;
    }

    return n;
}

CDungeonEventData *SlotNamed(const char *prefix) {
    for (CDungeonEventData &data : NowEventMan->event) {
        if (data.event != nullptr && data.enabled && std::strncmp(data.event->name, prefix, std::strlen(prefix)) == 0) {
            return &data;
        }
    }

    return nullptr;
}

// The gate's way out with the lock's number (out_N for gatekey_N), as UseGateKey finds it.
CDungeonEventData *WayOut(const CDungeonEventData &lock) {
    const char *suffix = std::strchr(lock.event->name, '_');

    for (CDungeonEventData &data : NowEventMan->event) {
        const char *own = data.event != nullptr ? std::strchr(data.event->name, '_') : nullptr;

        if (suffix != nullptr && own != nullptr && data.enabled && std::strncmp(data.event->name, "out", 3) == 0 && std::strcmp(own, suffix) == 0) {
            return &data;
        }
    }

    return SlotNamed("out");
}

// What the floor holds, once per floor: the catalogue's census.
void FloorLines() {
    int small = 0, large = 0, trapped = 0, mimics = 0, atla = 0, heal = 0, water = 0, circles = 0;

    for (const DUNGEON_EVENT &event : NowDngMap->events) {
        if (event.kind == DNG_EVENT_TREASURE_BOX) {
            const TREASURE_BOX &box = NowDngMap->boxes[event.index];

            (box.kind == TREASURE_BOX_LARGE ? large : small)++;
            trapped += box.trap_no != 0 ? 1 : 0;
        } else if (event.kind == DNG_EVENT_MIMIC) {
            mimics++;
        } else if (event.kind == DNG_EVENT_ATRA && NowDngMap->atra[event.index].used != 0) {
            atla++;
        }
    }

    for (int i = 0; i < 400; i++) {
        int parts_no = NowDngMap->cells[i].parts_no;

        if (parts_no != MAP_PARTS_NONE) {
            heal += NowDngMap->parts[parts_no].heal_on != 0 ? 1 : 0;
            water += NowDngMap->parts[parts_no].water.used != 0 ? 1 : 0;
        }
    }

    for (const MAP_TRAP_CIRCLE &circle : NowDngMap->trap_circle) {
        circles += circle.state != 0 ? 1 : 0;
    }

    std::fprintf(stderr, "duntest: floor map %d floor %d (player %d%s): small chests %d, large %d, trapped %d, mimics %d, atla %d, heal parts %d, "
                         "water parts %d, trap circles %d, gate key %d\n",
                 selectMapNo, (int) UserStatus->cur_floor, coop::LinkPlayer().n(), CoopWorldsApart() ? ", apart" : "", small, large, trapped, mimics, atla,
                 heal, water, circles, NowDngMap->gate_key_no);

    std::string list;

    for (const CDungeonEventData &data : NowEventMan->event) {
        if (data.event != nullptr && data.enabled) {
            char one[96];

            std::snprintf(one, sizeof one, " %s(script %d hold %d switch %d chara %d)", data.event->name, data.event->script_no, data.hold,
                          data.switch_on, data.event->chara_no);
            list += one;
        }
    }

    std::fprintf(stderr, "duntest: events:%s\n", list.c_str());
}

int NearestChest(bool large) {
    float best = 1.0e9f;
    int   chosen = -1;

    for (int i = 0; i < 48; i++) {
        const DUNGEON_EVENT &event = NowDngMap->events[i];

        if (event.kind != DNG_EVENT_TREASURE_BOX || NowDngMap->boxes[event.index].closed == 0 ||
            (NowDngMap->boxes[event.index].kind == TREASURE_BOX_LARGE) != large) {
            continue;
        }

        float distance = DistVector((float *) event.pos, CharaMain.pos);

        if (distance < best) {
            best = distance;
            chosen = i;
        }
    }

    return chosen;
}

// Puts the user at the object (and sets the object up). False when the floor has none: the line says so.
// Whether the game's searches find the target slot, and only it, from at: player 1's Square and the gate's Cross ask
// SearchDataSlotPos (3D, the slot's reach), her Cross SearchDataSlotPos2 (2D, 40 up or down, reach + 10).
bool Finds(int who, const float *from) {
    float at[4] = {from[0], from[1], from[2], 1.0f};

    return NowEventMan->SearchDataSlotPos2(at) == g_test.target && (who != 1 || NowEventMan->SearchDataSlotPos(at) == g_test.target);
}

// The floor under (x, z) within 8 of y, as the dungeon walk finds it.
bool GroundAt(float x, float y, float z, float *ground) {
    constexpr float kReach = 8.0f;
    float           at[4] = {x, y + kReach, z, 1.0f};
    CCPoly         *polys;
    const int       count = GatherPolys(at, &polys);
    CCPoly          poly;
    sceVu0FVECTOR   hit;

    if (count <= 0 || !GetFootPoly(at, 2.0f * kReach, &poly, hit, polys, count, 0)) {
        return false;
    }

    *ground = hit[1];
    return true;
}

// The spot a player is put by a chest (ApartPiero, the descend's DC_COOP_DUNTEST_CHEST_BY): a plain one's first spot round its point with
// ground under it, half its reach out (Divine Beast Cave floor 2's first chest stands where its own point has no floor: put there the
// player fell, the floor's script 5 over and over), then 0.8 of it; on its point otherwise (and for the clown's, as x-clown-apart had it).
// Its ring's index, -1 on the point.
static int ChestSpot(const DUNGEON_EVENT &chest, bool plain, float *spot) {
    spot[0] = chest.pos[0];
    spot[1] = chest.pos[1];
    spot[2] = chest.pos[2];
    spot[3] = 1.0f;
    for (int k = 0; plain && k < 16; k++) {
        const float angle = (float) (k % 8) * 0.785398f;
        const float far = (k < 8 ? 0.5f : 0.8f) * chest.radius;
        float       ground;

        if (GroundAt(chest.pos[0] + std::cos(angle) * far, chest.pos[1], chest.pos[2] + std::sin(angle) * far, &ground)) {
            spot[0] = chest.pos[0] + std::cos(angle) * far;
            spot[1] = ground;
            spot[2] = chest.pos[2] + std::sin(angle) * far;
            return k;
        }
    }
    return -1;
}

// Puts the user on the slot: the first spot round its point with ground under it from which the searches find it.
void SlotSpot(CDungeonEventData *slot) {
    g_test.target = slot;
    sceVu0CopyVector(g_test.target_at, slot->pos);
    g_test.check = -1;

    if (Mutated("placeraw")) {
        PutAt(g_test.who, slot->pos);
        return;
    }

    const float reach = slot->event->radius;

    for (int k = 0; k < 17; k++) {
        const float angle = (float) ((k - 1) % 8) * 0.785398f;
        const float far = k == 0 ? 0.0f : k <= 8 ? 0.5f : 0.85f;
        float       at[4] = {slot->pos[0] + std::cos(angle) * reach * far, slot->pos[1], slot->pos[2] + std::sin(angle) * reach * far, 1.0f};
        float       ground;

        if (!GroundAt(at[0], at[1], at[2], &ground)) {
            continue;
        }

        at[1] = ground;

        if (!Finds(g_test.who, at)) {
            continue;
        }

        PutAt(g_test.who, at);
        sceVu0CopyVector(g_test.spot, at);
        g_test.check = NetplayTestPressClock() + 12;

        if (g_test.who == 1 && NowCamera__3 != nullptr) {
            NowCamera__3->SetFollow(at[0], at[1], at[2]);
            NowCamera__3->Step(-1); // the eye onto its follow point at once (no steps between)
        }

        std::fprintf(stderr, "duntest: p%d at event %s: spot %d at (%.1f %.1f %.1f) on its floor, its point (%.1f %.1f %.1f) reach %.1f\n", g_test.who,
                     slot->event->name, k, at[0], at[1], at[2], slot->pos[0], slot->pos[1], slot->pos[2], reach);
        return;
    }

    PutAt(g_test.who, slot->pos);
    std::fprintf(stderr, "duntest: p%d at event %s: no spot with floor from which the game finds it, round (%.1f %.1f %.1f) reach %.1f\n", g_test.who,
                 slot->event->name, slot->pos[0], slot->pos[1], slot->pos[2], reach);
}

// 12 ticks after the put, once: the user still stands there and the searches still find the slot.
void Kept(std::int64_t clock) {
    if (g_test.target == nullptr || g_test.check < 0 || clock < g_test.check) {
        return;
    }

    g_test.check = -1;

    const float *user = UserPos(g_test.who);
    const bool   stands = user[1] > g_test.spot[1] - 2.0f;
    const bool   finds = Finds(g_test.who, user);

    std::fprintf(stderr, "duntest: p%d at event %s: %s at (%.1f %.1f %.1f)\n", g_test.who, g_test.target->event->name,
                 stands && finds ? "kept" : !stands ? "FAIL: the user left the spot (fell)" : "FAIL: the game no longer finds the slot", user[0], user[1],
                 user[2]);
}

bool PlaceInScope(); // (below)

// coop-revivecross-red (test_revive's two chest rows, red on main 29554631): the other player knocked down where it stands, the game's
// player by the co-op down (PlayerGoesDown), any other by its own body's fall in its own scope. The driver steps in its user's scope
// (Place), and the fall was called there, in "the default scope" that R3 S12 took away: with player 1 the user it read the resident's
// own record (the scope LINT's "resident's body read in its own scope", then an access violation in PartnerFalls). It also asked
// "player 1" by number for the game's player. DC_COOP_MUTATE=duntest_down_unscoped (twin): called in the user's scope, as before.
static bool KnockOtherDown() {
    const int other = Other();

    if (InGlobals(other)) {
        return PlayerGoesDown();
    }
    if (Mutated("duntest_down_unscoped")) {
        PartnerFalls("duntest");
        return true;
    }
    BodyScope body(PlayerSlot(other));

    PartnerFalls("duntest");
    return true;
}

// (coop-sixlintdown: the driver's step in its user's own body scope; R3 S11, Jep 11-29: player 1's his own slot too, not slot 1)
bool Place() {
    BodyScope user(PlayerSlot(g_test.who));

    return PlaceInScope();
}

bool PlaceInScope() {
    const std::string &o = g_test.object;
    float             *user = UserPos(g_test.who);
    const char        *what = o.c_str();

    const bool big = o == "large" || o == "trapped" || o == "piero";

    if (o == "small" || big || o == "mimic" || o == "map" || o == "crystal") {
        int chosen = NearestChest(big);

        // Wise Owl Forest's first floor has no large chest: the nearest small one becomes one, with a weapon in it.
        if (chosen < 0 && big && (chosen = NearestChest(false)) >= 0) {
            TREASURE_BOX &made = NowDngMap->boxes[NowDngMap->events[chosen].index];

            made.kind = TREASURE_BOX_LARGE;
            made.item_no = ITEM_WEAPON_BONE_SLINGSHOT;
            std::fprintf(stderr, "duntest: no large chest: small chest event %d made large with item %d\n", chosen, made.item_no);
        }

        if (chosen < 0) {
            std::fprintf(stderr, "duntest: no closed %s chest on the floor\n", big ? "large" : "small");
            return false;
        }

        DUNGEON_EVENT &event = NowDngMap->events[chosen];
        TREASURE_BOX  &box = NowDngMap->boxes[event.index];

        if (o == "large") {
            box.trap_no = 0;
        } else if (o == "trapped") {
            box.trap_no = TestEnvInt("DC_COOP_DUNTEST_TRAP", 1);
        } else if (o == "piero") {
            box.trap_no = 5; // coop-p2prompt: the clown's chest (event script 16)
            // coop-bagoverflow: DC_COOP_DUNTEST_FULL=1 fills the opener's bag with bread first (player 1's the party's pack by
            // retail's GetItem, player 2's her own bag), so the clown's pick has no room
            // DC_COOP_DUNTEST_FULL=2 (a shared overflow): the weapon the test makes the clown's second item (DC_COOP_TEST_PIERO_ITEM)
            // fills its owner's ten weapon slots (the party's, by retail's GetItem), the party's flag that sets put back
            const int weapon = TestEnvInt("DC_COOP_TEST_PIERO_ITEM", -1);

            if (TestEnvInt("DC_COOP_DUNTEST_FULL", 0) == 2 && weapon >= ITEM_WEAPON_START) {
                auto     *status = (CDngStatusData *) UserStatus;
                const int owner = (s8) WeaponList[weapon - ITEM_WEAPON_START].owner;
                int       held = 0, put = 0;

                for (; put < 20; put++) {
                    held = 0;
                    for (int s = 0; s < 10; s++) {
                        held += status->chara_weapons[owner][s].item_no >= ITEM_WEAPON_START ? 1 : 0;
                    }
                    if (held >= 10) {
                        break;
                    }
                    status->GetItem(weapon, 0);
                }
                status->overflow_flag = false;
                std::fprintf(stderr, "duntest: member %d's weapons filled with weapon %d (%d put): %s\n", owner, weapon, put, held >= 10 ? "full" : "FAIL not full");
            } else if (TestEnvInt("DC_COOP_DUNTEST_FULL", 0) != 0) {
                auto *status = (CDngStatusData *) UserStatus;
                int   put = 0;

                for (; put < 300; put++) {
                    if (g_test.who == 1 ? status->CheckItemGet(ITEM_BREAD) != 0 : !PartnerGetItem(g_test.who, ITEM_BREAD, -1, false)) {
                        break;
                    }
                    if (g_test.who == 1) {
                        status->GetItem(ITEM_BREAD, 0);
                    }
                }
                const int refused = PartnerCheckItemGet(g_test.who, ITEM_BREAD);
                std::fprintf(stderr, "duntest: p%d's bag filled with item %d (%d put): %s\n", g_test.who, (int) ITEM_BREAD, put, refused != 0 ? "full" : "FAIL not full");
            }
        } else if (o == "map") {
            box.item_no = ITEM_MAP;
        } else if (o == "crystal") {
            box.item_no = ITEM_MAP + 1; // the magic crystal (OpenBox: ITEM_MAP and the one after it)
        } else if (o == "mimic") {
            int monster = -1;

            for (int i = 0; i < 16 && monster < 0; i++) {
                monster = NowMonstorUnit->monster[i].state == 1 && NowMonstorUnit->monster[i].hp > 0 ? i : -1;
            }

            if (monster < 0) {
                std::fprintf(stderr, "duntest: no sleeping monster to be the mimic\n");
                return false;
            }

            event.kind = DNG_EVENT_MIMIC;
            box.item_no = monster;
        }

        if ((o == "small" || big) && TestEnvInt("DC_COOP_DUNTEST_ITEM", -1) >= 0) {
            box.item_no = TestEnvInt("DC_COOP_DUNTEST_ITEM", -1);
        }

        g_test.box = event.index;
        g_test.event = chosen;
        g_test.item = o == "mimic" || o == "map" || o == "crystal" ? -1 : box.item_no;
        sceVu0CopyVector(g_test.spot, event.pos);
        PutAt(g_test.who, event.pos);
        // coop-revivecross: DC_COOP_DUNTEST_DOWN=1 knocks the other player down where it stands; =<d>:<s> puts it d along x from the
        // chest first, and the user s along x from the chest (the same way), so the chest and the body are both in the user's reach.
        // (a distance written r<k> is k times the chest's own reach, event.radius)
        if (const char *down = TestEnv("DC_COOP_DUNTEST_DOWN"); down != nullptr && *down != '0') {
            const char *colon = std::strchr(down, ':');
            const auto  along = [&](const char *text) { return text[0] == 'r' ? (float) std::atof(text + 1) * event.radius : (float) std::atof(text); };
            const int   other = Other();

            if (colon != nullptr) {
                sceVu0FVECTOR body, user_at;

                sceVu0CopyVector(body, event.pos);
                sceVu0CopyVector(user_at, event.pos);
                body[0] += along(down);
                user_at[0] += along(colon + 1);
                PutAt(other, body);
                PutAt(g_test.who, user_at);
            }
            const bool knocked = KnockOtherDown(); // (coop-revivecross-red: the other in its own scope)

            std::fprintf(stderr, "duntest: p%d knocked down %.0f from the chest, p%d %.0f from it and %.0f from the body: %s\n", other,
                         DistVector(event.pos, UserPos(other)), g_test.who, DistVector(event.pos, UserPos(g_test.who)),
                         DistVector(UserPos(other), UserPos(g_test.who)), knocked ? "down" : "FAIL not down");
        }
        // coop-v03pt2-chests: DC_COOP_DUNTEST_MONSTER=<d>: the floor's living monster nearest the chest is put d along x from it (the
        // monster's own wake and chase then meet the opener there), "duntest: monster N put d from the chest".
        if (const int d = TestEnvInt("DC_COOP_DUNTEST_MONSTER", 0); d != 0 && NowMonstorUnit != nullptr) {
            float best = 1.0e9f;
            int   nearest = -1;

            for (int i = 0; i < 16; i++) {
                float at[4];

                if (NowMonstorUnit->monster[i].state < 1 || NowMonstorUnit->monster[i].hp <= 0) {
                    continue;
                }
                NowMonstorUnit->chara[i][0].GetPosition(at);
                if (const float far = DistVector(at, event.pos); far < best) {
                    best = far;
                    nearest = i;
                }
            }
            if (nearest >= 0) {
                sceVu0FVECTOR at;

                sceVu0CopyVector(at, event.pos);
                at[0] += (float) d;
                NowMonstorUnit->chara[nearest][0].SetPosition(at);
                std::fprintf(stderr, "duntest: monster %d put %d from the chest (was %.0f)\n", nearest, d, best);
                // (=<d>:<o>: and the other player o the other way along x, farther from the monster than the user but in its reach)
                if (const char *colon = std::strchr(TestEnv("DC_COOP_DUNTEST_MONSTER"), ':'); colon != nullptr) {
                    sceVu0FVECTOR other_at;

                    sceVu0CopyVector(other_at, event.pos);
                    other_at[0] -= (float) std::atof(colon + 1);
                    PutAt(Other(), other_at);
                    std::fprintf(stderr, "duntest: p%d put %.0f from the monster, p%d %.0f\n", Other(), DistVector(other_at, at), g_test.who,
                                 DistVector(event.pos, at));
                }
            } else {
                std::fprintf(stderr, "duntest: no living monster to put by the chest\n");
            }
        }
        std::fprintf(stderr, "duntest: put p%d on %s chest event %d (box %d, kind %d, trap %d, item %d, reach %.0f), other %.0f away\n", g_test.who, what,
                     chosen, event.index, box.kind, box.trap_no, box.item_no, event.radius, DistVector(event.pos, UserPos(Other())));
        return true;
    }

    if (o == "atla") {
        float best = 1.0e9f;

        for (int i = 0; i < 48; i++) {
            const DUNGEON_EVENT &event = NowDngMap->events[i];

            if (event.kind == DNG_EVENT_ATRA && NowDngMap->atra[event.index].used != 0 && DistVector((float *) event.pos, CharaMain.pos) < best) {
                best = DistVector((float *) event.pos, CharaMain.pos);
                g_test.event = i;
            }
        }

        if (g_test.event < 0) {
            std::fprintf(stderr, "duntest: no Atla on the floor\n");
            return false;
        }

        g_test.box = NowDngMap->events[g_test.event].index;
        sceVu0CopyVector(g_test.spot, NowDngMap->events[g_test.event].pos);
        // coop-atlaparts (GitHub #265) DC_COOP_DUNTEST_ATLA_SPENT=1: the ball's random entry is taken on the dungeon's other floors
        // till it has no ball left, as the other player's copy, apart on another floor that drew the same entry, takes it there and
        // its progress applies here (getAtraToSaveData's body): this floor's ball still holds the spent entry, as it was drawn.
        if (TestEnvOn("DC_COOP_DUNTEST_ATLA_SPENT")) {
            const int  drawn = NowDngMap->atra[g_test.box].atra_no;
            ATRA_SAVE &entry = UserStatus->atra_registry[selectMapNo][drawn];
            const int  id = entry.id;
            int        taken = 0;

            for (int floor = 0; floor < 40 && (entry.floor == -1 || entry.floor == -2) && entry.refcount > 0; floor++) {
                int slots[8];

                ((CDngStatusData *) UserStatus)->SetCopyAtraList(selectMapNo, floor, slots);
                if (floor != UserStatus->cur_floor && std::find(slots, slots + 8, -2) != slots + 8) {
                    getAtraToSaveData(id, drawn, SaveData, selectMapNo, floor);
                    taken++;
                }
            }
            std::fprintf(stderr, "duntest: atla spent: ball %d's entry %d (atla %d, half %d) taken %d times on other floors: count %d, id %d\n", g_test.box,
                         drawn, id, (int) entry.floor, taken, (int) entry.refcount, (int) entry.id);
        }
        // coop-atlafly: DC_COOP_DUNTEST_ATLA_SIDE=<degrees>: the user 11 from the ball's middle at that bearing (0 its +z), as the
        // rc1 playtest's opener stood, so the effect is turned to her (on the ball itself it is never turned)
        if (const int side = TestEnvInt("DC_COOP_DUNTEST_ATLA_SIDE", -1000); side > -1000) {
            const float yaw = (float) side * PI / 180.0f;

            g_test.spot[0] = NowDngMap->atra[g_test.box].pos[0] + 11.0f * sinf(yaw);
            g_test.spot[2] = NowDngMap->atra[g_test.box].pos[2] + 11.0f * cosf(yaw);

            // ... and the other player 35 out behind her on the same bearing, facing the ball, so the other's camera has both in view
            const int     other = Other();
            const float   side_yaw = yaw;
            sceVu0FVECTOR there = {NowDngMap->atra[g_test.box].pos[0] + 35.0f * sinf(side_yaw), UserPos(other)[1],
                                   NowDngMap->atra[g_test.box].pos[2] + 35.0f * cosf(side_yaw), 1.0f};
            const float   face = side_yaw + PI;

            PutAt(other, there);
            if (other == 1) {
                CharaMain.SetRotation(0.0f, face, 0.0f);
            } else if (BodyScope watcher(PlayerSlot(other)); CurBody().chara != nullptr) { // (R3 S11, Jep 11-29: the watcher's own body, by number, as PutAt's)
                CurBody().chara->frame->SetRotation(0.0f, face, 0.0f);
                CurBody().heading[0] = sinf(face);
                CurBody().heading[1] = 0.0f;
                CurBody().heading[2] = cosf(face);
            }
            std::fprintf(stderr, "duntest: p%d watches from (%.1f %.1f) facing %.3f\n", other, there[0], there[2], face);
        }
        PutAt(g_test.who, g_test.spot);
        std::fprintf(stderr, "duntest: put p%d on atla event %d (ball %d) at (%.1f %.1f)\n", g_test.who, g_test.event, g_test.box, g_test.spot[0], g_test.spot[2]);
        return true;
    }

    // coop-pt1111b (item 14): thunder: the user's thunder hit (its weapon element's effect, CWeaponElFx, as a hit sets it in
    // retail's MonsterDamage) 200 behind the other player, along the way the other faces (whose camera follows behind, facing
    // that way): the hit is behind the other's view on the other's copy. The user stands at it, as the hitter would.
    if (o == "thunder") {
        const int     other = Other();
        const float  *there = UserPos(other);
        float         yaw = 0.0f;
        sceVu0FVECTOR ahead = {0.0f, 0.0f, 1.0f, 0.0f};

        if (other == 1) {
            sceVu0FVECTOR turn;

            CharaMain.GetRotation(turn);
            yaw = turn[1];
            ahead[0] = sinf(yaw);
            ahead[2] = cosf(yaw);
        } else {
            BodyScope watcher(PlayerSlot(other)); // (R3 S11, Jep 11-29: the other's own body and camera, by number, as PutAt's)

            sceVu0CopyVector(ahead, CurBody().heading);
            // Her camera (independent cameras) need not face along her heading: the way she looks is from her camera's eye to her.
            if (float angle = 0.0f, eye[4] = {0.0f, 0.0f, 0.0f, 1.0f}; CoopPartnerCamera(&angle, eye)) {
                const float dx = there[0] - eye[0], dz = there[2] - eye[2], len = sqrtf(dx * dx + dz * dz);

                if (len > 1.0f) {
                    ahead[0] = dx / len;
                    ahead[2] = dz / len;
                }
            }
        }
        g_test.spot[0] = there[0] - 200.0f * ahead[0];
        g_test.spot[1] = there[1] + 10.0f;
        g_test.spot[2] = there[2] - 200.0f * ahead[2];
        g_test.spot[3] = 1.0f;
        PutAt(g_test.who, g_test.spot);
        CWeaponElFx[0].Set(&g_test.spot, g_test.spot, 60.0f, WEAPON_ELEMENT_THUNDER, 12.0f);
        std::fprintf(stderr, "duntest: put p%d on thunder: its hit at (%.0f %.0f %.0f), 200 behind p%d facing (%.2f %.2f)\n", g_test.who, g_test.spot[0],
                     g_test.spot[1], g_test.spot[2], other, ahead[0], ahead[2]);
        return true;
    }

    if (o == "gold" || o == "item" || o == "gatekey") {
        sceVu0FVECTOR at;

        sceVu0CopyVector(at, user);
        // (coop-pt1111b: DC_COOP_DUNTEST_ITEM=N drops item N for item, a Prickly from a monster as item 20 had it)
        g_test.item = o == "item" ? TestEnvInt("DC_COOP_DUNTEST_ITEM", (int) ITEM_BREAD) : o == "gatekey" ? NowDngMap->gate_key_no : -1;
        // coop-pt1111b (item 20): DC_COOP_DUNTEST_TOWNMODE=N puts the town's mode (::GameMode, the town loop's own static) at N as the
        // drop falls, as the town's way into the dungeon leaves it (its entrance event, ED_MODE_EVENT 14; nothing on a floor sets it)
        if (const int town_mode = TestEnvInt("DC_COOP_DUNTEST_TOWNMODE", -1); town_mode >= 0) {
            std::fprintf(stderr, "duntest: the town's mode was %d on the floor, put at %d\n", (int) ::GameMode, town_mode);
            ::GameMode = town_mode;
        }
        // coop-pickup (Jep's rc1 B11 playtest): DC_COOP_DUNTEST_DOWN=1 knocks the other player down as the drop falls (his down held
        // her attachment's message until he got up): player 1 by his co-op down (PlayerGoesDown), the partner by her fall.
        if (TestEnvInt("DC_COOP_DUNTEST_DOWN", 0) != 0) {
            const bool down = KnockOtherDown(); // (as above)
            std::fprintf(stderr, "duntest: p%d knocked down as the drop falls: %s\n", Other(), down ? "down" : "FAIL not down");
        }
        // coop-stealback: DC_COOP_DUNTEST_FULL=1 fills the getter's bag with the item first (player 1's the party's pack, retail's
        // GetItem; player 2's own bag), so walking onto the drop is refused ("can't carry")
        if (TestEnvInt("DC_COOP_DUNTEST_FULL", 0) != 0 && g_test.item >= 0) {
            auto *status = (CDngStatusData *) UserStatus;
            int   put = 0;

            for (; put < 300; put++) {
                if (g_test.who == 1 ? status->CheckItemGet(g_test.item) != 0 : !PartnerGetItem(g_test.who, g_test.item, -1, false)) {
                    break;
                }
                if (g_test.who == 1) {
                    status->GetItem(g_test.item, 0);
                }
            }
            const int refused = PartnerCheckItemGet(g_test.who, g_test.item);
            std::fprintf(stderr, "duntest: p%d's bag filled with item %d (%d put): %s\n", g_test.who, g_test.item, put, refused != 0 ? "full" : "FAIL not full");
        }
        RandomItem->Set(at, 101, o == "gold" ? 50 : -1, o == "gold" ? -1 : g_test.item);
        sceVu0CopyVector(g_test.spot, at);
        std::fprintf(stderr, "duntest: put p%d on %s: dropped at (%.0f %.0f %.0f), item %d, other %.0f away\n", g_test.who, what, at[0], at[1], at[2],
                     g_test.item, DistVector(at, UserPos(Other())));
        return true;
    }

    if (o == "steal") {
        sceVu0FVECTOR at;
        const int     hitter = BodyMember(g_test.who); // (G2 round 3: coop_members' one rule)

        sceVu0CopyVector(at, user);
        at[0] += 30.0f;
        at[1] += 10.0f;
        g_test.item = TestEnvInt("DC_COOP_DUNTEST_ITEM", (int) ITEM_BREAD);
        if (TestEnvInt("DC_COOP_DUNTEST_DOWN", 0) != 0) {
            const bool down = KnockOtherDown(); // (as above)
            std::fprintf(stderr, "duntest: p%d knocked down as the drop falls: %s\n", Other(), down ? "down" : "FAIL not down");
        }
        StealSet(at, g_test.item, hitter);
        sceVu0CopyVector(g_test.spot, at);
        std::fprintf(stderr, "duntest: put p%d on steal: item %d stolen by member %d at (%.0f %.0f %.0f), other %.0f away\n", g_test.who, g_test.item, hitter,
                     at[0], at[1], at[2], DistVector(at, UserPos(Other())));
        return true;
    }

    if (o == "lock" || o == "gate" || o == "lockmsg") {
        CDungeonEventData *lock = SlotNamed("gatekey");

        if (lock == nullptr) {
            std::fprintf(stderr, "duntest: no gate lock on the floor\n");
            return false;
        }

        g_test.item = NowDngMap->gate_key_no;

        CDungeonEventData *spot = lock;

        if (o == "lock") {
            ((CDngStatusData *) UserStatus)->GetItem(g_test.item, 0);

            // coop-gatekeyno (x-gate-flow -KeyNo): the floor's gate key number made N once the key is in the ring, the lock's
            // script unchanged, as Jep's pack 8 session had them disagree. Both copies, the same tick.
            COOP_TEST_SWITCH(int, keyno, TestEnvInt("DC_COOP_DUNTEST_KEYNO", -1)); // (round 4: read again at each job)

            if (keyno > 0) {
                std::fprintf(stderr, "duntest: the floor's gate key %d made %d (DC_COOP_DUNTEST_KEYNO), its lock unchanged\n", g_test.item, keyno);
                NowDngMap->gate_key_no = keyno;
            }
        } else if (o == "lockmsg") {
            // coop-p2prompt: no key in the pack, so the lock's Cross only says it is locked.
        } else {
            spot = WayOut(*lock);
            lock->Stop();

            if (spot == nullptr) {
                std::fprintf(stderr, "duntest: no way out on the floor\n");
                return false;
            }

            spot->Start();
        }

        g_test.event = (int) (spot - NowEventMan->event);
        sceVu0CopyVector(g_test.spot, spot->pos);
        SlotSpot(spot);
        std::fprintf(stderr, "duntest: put p%d on %s event %s (script %d, hold %d, switch %d), key %d\n", g_test.who, what, spot->event->name,
                     spot->event->script_no, spot->hold, spot->switch_on, g_test.item);
        // coop-samevote test hook DC_COOP_DUNTEST_ON_GATE=P (1-6, gate): player P stands on the gate's own spot, nearer it than the user
        // (where its Cross reaches it), every copy alike: whose Cross starts the gate is not who stands nearest.
        if (const int on_gate = TestEnvInt("DC_COOP_DUNTEST_ON_GATE", 0); o == "gate" && on_gate >= 1 && on_gate <= kMaxPlayers && on_gate != g_test.who) {
            // (the user 8 off the gate's spot, still in its reach; player P on its far side, where the gate's own walls leave a body about 5 off)
            const float user_at[4] = {spot->pos[0] + 8.0f, spot->pos[1], spot->pos[2], 1.0f};
            const float near_at[4] = {spot->pos[0] - 2.0f, spot->pos[1], spot->pos[2], 1.0f};

            std::copy(user_at, user_at + 4, Steps().on_gate_user);
            std::copy(near_at, near_at + 4, Steps().on_gate_near);
            Steps().on_gate_held = true;

            PutAt(g_test.who, user_at);
            // (coop-mainreds2: by its own number, PutAt's own scope (PlayerSlot): put as "player 2" inside player P's scope, the put took player
            // 2's slot once PutAt scoped by number (coop-sixlintdown), and player 2 stood on the gate in player 3's place)
            PutAt(on_gate, near_at);
            std::fprintf(stderr, "duntest: player %d stands on gate %s at (%.0f %.0f), the user %.0f from it\n", on_gate, spot->event->name, spot->pos[0],
                         spot->pos[2], DistVector(spot->pos, UserPos(g_test.who)));
        }
        return true;
    }

    // coop-farcull: far: the user on the floor's event farthest (flat) from the other player, where the floor holds them (SlotSpot):
    // across the floor from the other (DC_COOP_DUNTEST_ALSO=far: him across the floor from her mimic).
    if (o == "far") {
        const float       *other = UserPos(Other());
        CDungeonEventData *spot = nullptr;
        float              best = -1.0f;

        for (CDungeonEventData &data : NowEventMan->event) {
            if (data.event == nullptr || !data.enabled) {
                continue;
            }
            const float away = std::hypot(data.pos[0] - other[0], data.pos[2] - other[2]);

            if (away > best) {
                best = away;
                spot = &data;
            }
        }
        if (spot == nullptr) {
            return false;
        }
        g_test.event = (int) (spot - NowEventMan->event);
        sceVu0CopyVector(g_test.spot, spot->pos);
        SlotSpot(spot);
        std::fprintf(stderr, "duntest: put p%d far, on event %s, %.0f from p%d\n", g_test.who, spot->event->name, best, Other());
        return true;
    }

    if (std::strncmp(what, "event:", 6) == 0) {
        CDungeonEventData *spot = SlotNamed(what + 6);

        if (spot == nullptr) {
            std::fprintf(stderr, "duntest: no event %s on the floor\n", what + 6);
            return false;
        }

        g_test.event = (int) (spot - NowEventMan->event);
        sceVu0CopyVector(g_test.spot, spot->pos);
        SlotSpot(spot);
        std::fprintf(stderr, "duntest: put p%d on event %s (script %d, hold %d, switch %d)\n", g_test.who, spot->event->name, spot->event->script_no,
                     spot->hold, spot->switch_on);
        return true;
    }

    if (o == "trap") {
        // Gold in both purses, so a money circle has something to take.
        UserStatus->money = 100;
        PartnerSetGilda(100);

        for (MAP_TRAP_CIRCLE &circle : NowDngMap->trap_circle) {
            if (circle.state == 0) {
                sceVu0CopyVector(circle.pos, user);
                circle.state = 1;
                circle.kind = TestEnvInt("DC_COOP_DUNTEST_TRAP", 6);
                circle.timer = 0.0f;
                g_test.box = (int) (&circle - NowDngMap->trap_circle);
                std::fprintf(stderr, "duntest: put p%d on trap circle %d kind %d, other %.0f away\n", g_test.who, g_test.box, circle.kind,
                             DistVector(circle.pos, UserPos(Other())));
                return true;
            }
        }

        std::fprintf(stderr, "duntest: no free trap circle slot\n");
        return false;
    }

    if (o == "break") {
        const int    chara = BodyMember(g_test.who); // (G2 round 3: coop_members' one rule)
        WEAPON_HAVE &weapon = UserStatus->chara_weapons[chara][(int) UserStatus->equipped_weapon_slot[chara]];
        const int    was = weapon.item_no;

        weapon.durability_f = 0.01f;

        const int broke = g_test.who == 1 ? BattleSubWeaponDmg(5.0f, 0) : PartnerWeaponWear(5.0f, 0);

        g_test.item = was;
        std::fprintf(stderr, "duntest: put p%d on break: weapon %d of member %d -> %d (wear returned %d), message %d\n", g_test.who, was, chara,
                     weapon.item_no, broke, (int) DngMessMan.message);
        return true;
    }

    if (o == "spring") {
        for (int i = 0; i < 400; i++) {
            int parts_no = NowDngMap->cells[i].parts_no;

            if (parts_no != MAP_PARTS_NONE && NowDngMap->parts[parts_no].heal_on != 0) {
                const CDungeonParts &part = NowDngMap->parts[parts_no];
                float                at[4] = {part.heal_pos[0] + 160.0f * (i % 20), part.heal_pos[1] - 2.0f, part.heal_pos[2] + 160.0f * (i / 20), 1.0f};

                for (int chara = 0; chara < 6; chara++) {
                    UserStatus->water_now[chara] = 10.0f;
                }

                sceVu0CopyVector(g_test.spot, at);
                PutAt(g_test.who, at);
                std::fprintf(stderr, "duntest: put p%d in the healing zone of cell %d at (%.0f %.0f %.0f)\n", g_test.who, i, at[0], at[1], at[2]);
                return true;
            }
        }

        // No healing zone (Wise Owl Forest's first floor): the middle of the first part with water, under its surface.
        for (int i = 0; i < 400; i++) {
            int parts_no = NowDngMap->cells[i].parts_no;

            if (parts_no != MAP_PARTS_NONE && NowDngMap->parts[parts_no].water.used != 0) {
                const PARTS_WATER &water = NowDngMap->parts[parts_no].water;
                float              at[4] = {160.0f * (i % 20) + (water.vertex[0][0] + water.vertex[3][0]) / 2.0f, water.vertex[0][1] - 2.0f,
                                            160.0f * (i / 20) + (water.vertex[0][2] + water.vertex[3][2]) / 2.0f, 1.0f};

                for (int chara = 0; chara < 6; chara++) {
                    UserStatus->water_now[chara] = 10.0f;
                }

                sceVu0CopyVector(g_test.spot, at);
                PutAt(g_test.who, at);
                std::fprintf(stderr, "duntest: put p%d in the water of cell %d at (%.0f %.0f %.0f)\n", g_test.who, i, at[0], at[1], at[2]);
                return true;
            }
        }

        std::fprintf(stderr, "duntest: no healing zone or water on the floor\n");
        return false;
    }

    std::fprintf(stderr, "duntest: unknown object %s\n", what);
    return false;
}

std::string State() {
    char        text[512];
    std::string object;

    if (g_test.event >= 0 && g_test.box >= 0 && g_test.object != "atla" && g_test.object != "trap") {
        const TREASURE_BOX &box = NowDngMap->boxes[g_test.box];

        std::snprintf(text, sizeof text, "box closed %d used %d event %d lid %.0f", box.closed, box.used, NowDngMap->events[g_test.event].kind,
                      box.lid_angle);
        object = text;
    } else if (g_test.object == "atla" && g_test.box >= 0) {
        std::snprintf(text, sizeof text, "ball used %d event %d", NowDngMap->atra[g_test.box].used, NowDngMap->events[g_test.event].kind);
        object = text;
    } else if (g_test.object == "trap" && g_test.box >= 0) {
        std::snprintf(text, sizeof text, "circle state %d", NowDngMap->trap_circle[g_test.box].state);
        object = text;
    } else if (g_test.event >= 0) {
        const CDungeonEventData &slot = NowEventMan->event[g_test.event];

        std::snprintf(text, sizeof text, "slot hold %d switch %d", slot.hold, slot.switch_on);
        object = text;
    } else {
        object = "-";
    }

    g_test.object_now = object;

    CDungeonEventData *lock = SlotNamed("gatekey");
    int                p1 = UserStatus->cur_chara;
    // (R3 S11, Jep 11-29: the pair partner the game's player, a joiner's copy apart: its member and state are the globals', its slot no body)
    const bool         resident = ScopeIsResident();
    int                p2 = resident ? p1 : CurBody().loaded_chara;
    const int          j = TestJoinerPlayer(); // (coop-seat3r2: the pair partner's fields by its number, "p2" or its seat's: read alike at any --seat)

    // (coop-gatekeyrows: ring, the party's key ring wherever this copy keeps it; since coop-worldkeys a picked-up gate key goes
    // there, in neither player's bag, so the pack's count never moved for it)
    std::snprintf(text, sizeof text,
                  "task %d floor %d/%d %s; gold p1 %d p%d %d; item %d pack %d bag %d ring %d; map %d crystal %d; lock %d; water p1 %.0f p%d %.0f; hp p1 %d p%d %d; "
                  "busy %d down %d; apart %d; sysmes %d dngmes %d",
                  (int) gameTask, selectMapNo, (int) UserStatus->cur_floor, object.c_str(), (int) UserStatus->money, j, PartnerGilda(), g_test.item,
                  Count(UserStatus->item_pack, g_test.item), Count(PartnerPack(), g_test.item), RingCount(g_test.item), (int) BtEquipMap, (int) BtEquipMasuisyou,
                  lock != nullptr ? lock->switch_on : -1, UserStatus->water_now[p1], j, p2 >= 0 ? UserStatus->water_now[p2] : -1.0f,
                  (int) UserStatus->hp[p1], j, p2 >= 0 ? (int) UserStatus->hp[p2] : -1, resident ? 0 : CurBody().busy, resident ? 0 : CurBody().down,
                  (int) CoopWorldsApart(), SystemMesNo,
                  (int) DngMessMan.message);
    return text;
}

// descend: DC_COOP_DUNTEST_FLOORS floors in all (default 3). After DC_COOP_DUNTEST_WAIT ticks of play on a floor (default 120;
// DC_COOP_DUNTEST_APART_WAIT apart, default 900) its gate's lock opens as its key opens it; together the user is put on the
// way out (the user's Cross, the test's presses, asks the other, whose answer DC_WORLDS_TEST_VOTE gives); apart this copy's own
// player takes the gate's script at once, as netplay's DC_NETPLAY_NEXT_FLOOR runs it.
void Descend(int floor) {
    static const int floors = TestEnvInt("DC_COOP_DUNTEST_FLOORS", 3);
    static const int wait = TestEnvInt("DC_COOP_DUNTEST_WAIT", 120);
    static const int apart_wait = TestEnvInt("DC_COOP_DUNTEST_APART_WAIT", 900);
    // coop-fx51d: DC_COOP_DUNTEST_WAIT=ready: together, the gate on the floor's first tick of play with the partner on it
    // (past its opening scene, and on a state fixture past its load) instead of after a tick count, once a floor or merge;
    // the copy says "ready at tick" (the link tick, the shortest line's anchor).
    static const bool wait_ready = TestEnvIs("DC_COOP_DUNTEST_WAIT", "ready");
    static const bool fixture = TestEnv("DC_STATE_LOAD_AT") != nullptr;
    DunSteps        &steps = Steps();
    int             &on_floor = steps.on_floor;
    int             &ticks = steps.ticks;
    bool            &was_apart = steps.was_apart;
    bool            &ready_fired = steps.ready_fired;
    const bool       apart = CoopWorldsApart();

    // coop-floorfollow: counted from the floor's start or the pair's merge on it (both copies on one link tick). The count is
    // not in the state set: the one caught up at a merge kept its own (its floor's play apart), opened its gate and put its
    // player on it 4 ticks into the lockstep, alone: OUT OF SYNC at the next checksum (x-dungeon-descent -Case ahead, F10).
    if (floor != on_floor || apart != was_apart) {
        on_floor = floor;
        was_apart = apart;
        ticks = 0;
        ready_fired = false;
    }
    // R3 S9c (Jep): DC_COOP_DUNTEST_THEN=P: once this copy's group plays without player 1 with P its leader the game's player (every copy of
    // the group on one tick), P is the user and the gate is taken again (its next floor): the host-less group's own gate.
    static const int then = TestEnvInt("DC_COOP_DUNTEST_THEN", 0);
    bool            &then_done = steps.then_done;

    if (then >= 2 && then_done) {
        g_test.who = then; // (its user, on a copy that took the step with the state: g_test is each copy's own)
    }
    if (then >= 2 && !then_done && !apart && CoopWorldsGroupResident() == then) {
        then_done = true;
        g_test.who = then;
        ready_fired = false;
        std::fprintf(stderr, "duntest: descend: floor %d: the group without player 1, player %d the game's player: player %d takes the gate next\n",
                     (int) UserStatus->cur_floor, then, then);
    }

    if (!CoopPlainPlay()) {
        return;
    }

    // coop-b6monsters (x-floor7-zone): DC_COOP_DUNTEST_WAKE_LAST=D: on the last floor's first tick of play together, two
    // sleeping monsters put D either side of the player and woken, as Jep's floor 7 woke two as its scene ended (his
    // monsters 5 and 11, about 190 from him). Both copies, the same tick.
    static const int wake_last = TestEnvInt("DC_COOP_DUNTEST_WAKE_LAST", 0);

    if (++ticks == 1 && wake_last > 0 && !apart && NowMonstorUnit != nullptr && UserStatus->cur_floor + 1 >= floors) {
        int woken = 0;

        for (int i = 0; i < 16 && woken < 2; i++) {
            if (NowMonstorUnit->monster[i].state != 1 || NowMonstorUnit->monster[i].hp <= 0) {
                continue;
            }

            const float side = woken == 0 ? -1.0f : 1.0f;
            float       at[4] = {CharaMain.pos[0] - (float) wake_last, CharaMain.pos[1], CharaMain.pos[2] + side * 60.0f, 1.0f};

            NowMonstorUnit->chara[i][0].SetPosition(at);
            NowMonstorUnit->monster[i].state = 2;
            woken++;
            std::fprintf(stderr, "duntest: last floor: monster %d woken %d from p1 at (%.0f %.0f)\n", i, wake_last, at[0], at[2]);
        }
    }

    // coop-fx51d (x-dungeon-descent -Case ahead -Seamless on dun1-f1: under load the leaver's copy was still in its gate and the
    // next floor's opening scene when the follower's 900 ticks ran out, so the follower built a floor of its own, both took
    // themselves as there first and the merge went as a plain join): DC_COOP_DUNTEST_APART_WAIT=peer: apart, this copy's
    // gate once the other is heard playing a deeper floor of this dungeon (past its opening scene), not after a tick count.
    // =peerway: once the other is heard on its way onto the next floor (its stairs or the floor's opening scene, -2): the
    // follower sets out while the user is still on the way (x-dungeon-descent-ahead-seamless-p1~arrive_setout's case).
    static const bool apart_way = TestEnvIs("DC_COOP_DUNTEST_APART_WAIT", "peerway");
    static const bool apart_peer = TestEnvIs("DC_COOP_DUNTEST_APART_WAIT", "peer") || apart_way;
    int              &peer_fired = steps.peer_fired;
    // coop-six wave 4 (the load measurement's single-player baseline): DC_COOP_DUNTEST_ALONE=1: a copy with no link (player 1's
    // alone) takes its gate as an apart copy does, after DC_COOP_DUNTEST_WAIT ticks of play: the floor menu that follows takes the
    // script's own Cross, a real press, as the linked cases'.
    static const bool alone = TestEnvOn("DC_COOP_DUNTEST_ALONE") && !NetplayLinkUp();

    // coop-forcefloor: DC_COOP_DUNTEST_APART_WAIT=heard: apart, this copy's gate once the other copy is heard in a town since the
    // split (its player's member and whereabouts known: a fenced floor's gate asks by them; heard still on its way out, its call
    // found it busy leaving), not after a tick count.
    static const bool apart_heard = TestEnvIs("DC_COOP_DUNTEST_APART_WAIT", "heard");
    int              &heard_fired = steps.heard_fired;

    if (apart && apart_heard) {
        if (heard_fired == floor || !CoopWorldsPeerHeardInTown()) {
            return;
        }
        heard_fired = floor;
        std::fprintf(stderr, "duntest: descend: floor %d, apart: the other copy is heard in a town: this copy takes its gate\n", (int) UserStatus->cur_floor);
    } else if (apart && apart_peer) {
        // (loud when it never comes: 3600 ticks of play apart on this floor without the other heard deeper)
        if (peer_fired != floor && ticks == 3600) {
            std::fprintf(stderr, "duntest: descend: FAIL floor %d, apart: the other never heard playing a deeper floor in %d ticks\n",
                         (int) UserStatus->cur_floor, ticks);
        }
        const int peer = CoopWorldsPeerFloorIn(selectMapNo);
        // coop-entrwin: DC_COOP_DUNTEST_APART_DELAY=N: the follower's gate N ticks of play after the other is first heard so, not
        // at once (the entrance window's rows: arrivals a set time apart, the gate's own script some 44 ticks on top).
        static const int delay = TestEnvInt("DC_COOP_DUNTEST_APART_DELAY", 0);
        int             &heard_floor = steps.heard_floor;
        int             &heard_tick = steps.heard_tick;

        if (peer_fired != floor && delay > 0 && (heard_floor == floor || (apart_way ? peer == -2 : peer > (int) UserStatus->cur_floor))) {
            if (heard_floor != floor) {
                heard_floor = floor;
                heard_tick = ticks;
            }
            if (ticks - heard_tick < delay) {
                return;
            }
        } else if (peer_fired == floor || (apart_way ? peer != -2 : peer <= (int) UserStatus->cur_floor)) {
            return;
        }
        // coop-clownchest: DC_COOP_DUNTEST_APART_GO=<file>: and not before the test writes that file (x-clown-apart: once the user's
        // clown prompt is open, or its pick given), so the merge comes at that point of the user's play, not after a tick count.
        if (static const char *go = TestEnv("DC_COOP_DUNTEST_APART_GO"); go != nullptr) {
            std::error_code missing;

            if (!std::filesystem::exists(go, missing)) {
                return;
            }
        }
        peer_fired = floor;
        std::fprintf(stderr, "duntest: descend: floor %d, apart: the other is heard %s (%d): this copy follows\n", (int) UserStatus->cur_floor,
                     apart_way ? "on its way onto the next floor" : "playing a deeper floor", peer);
    } else if (!apart && !alone && wait_ready) {
        // (coop-entrance: and past the zone test hook's picks, a trade before the gate)
        // coop-dungeonreds (x-dungeon-descent-together-p2, menu-p2: floors 0 1 only): and past every arrival walk-in (a merge's
        // walker plays its own entrance in arrival order, 600+ ticks for the second): put on the gate while hers still played, she was
        // walked back to its way in and her Crosses there opened no gate.
        BodyScope pair(PlayerSlot(PairBodyPlayer())); // (R3 S9c: the default scope's, player 2's, which is the game's player's in her group)

        if (ready_fired || FloorIntro() || CurBody().chara == nullptr || !CurBody().visible || NetplayStateLoadPending() ||
            (fixture && !NetplayStateFileLoaded()) || ZoneTestPending() || ArrivalWalkPlayer().has()) {
            return;
        }
        ready_fired = true;
        std::fprintf(stderr, "duntest: descend: floor %d ready at tick %lld (playing together, the partner on the floor)\n", (int) UserStatus->cur_floor,
                     (long long) NetplayLinkTick());
    } else if (ticks != (apart ? apart_wait : wait)) {
        return;
    }

    if (UserStatus->cur_floor + 1 >= floors) {
        std::fprintf(stderr, "duntest: descend: floor %d is the last (player %d)\n", (int) UserStatus->cur_floor, coop::LinkPlayer().n());
        return;
    }

    CDungeonEventData *lock = SlotNamed("gatekey");
    CDungeonEventData *out = lock != nullptr ? WayOut(*lock) : SlotNamed("out");

    BodyScope pair(PlayerSlot(PairBodyPlayer())); // (R3 S9c, as above)

    if (out == nullptr || (!apart && !alone && CurBody().chara == nullptr)) {
        std::fprintf(stderr, "duntest: descend: no way out on floor %d (partner %d)\n", (int) UserStatus->cur_floor, CurBody().chara != nullptr ? 1 : 0);
        return;
    }

    if (lock != nullptr) {
        lock->Stop();
    }

    out->Start();

    if (apart || alone) {
        BtEventInfo.script_no = out->event->script_no;
        BtEventInfo.ext_memory = out->event->ext_mem;
        BtEventInfo.event_marker = true;
        BtEventInfo.action_mode = 1;
        sceVu0CopyVector(BtEventInfo.position, out->pos);
        sceVu0CopyVector(BtEventInfo.direction, out->dir);
        gameTask = GAME_TASK_SCRIPT_START;
        std::fprintf(stderr, "duntest: descend: floor %d, apart: this copy's player (player %d) takes gate %s\n", (int) UserStatus->cur_floor,
                     coop::LinkPlayer().n(), out->event->name);
        return;
    }

    // (R3 S9b, Jep: DC_COOP_DUNTEST_ONCE=1: the first gate alone. A host back in a host-less group by catch-up takes the group's
    // count with its state (coop-duntestonce: per copy, his copy alone put him on the gate again))
    static const bool once = TestEnvOn("DC_COOP_DUNTEST_ONCE");
    bool             &put_once = steps.put_once;

    if (once && put_once) {
        return;
    }
    put_once = true;
    // coop-chestarrive (#308, the role swap the other way): DC_COOP_DUNTEST_CHEST_BY=P: on every copy, as the user is put on the gate, player P
    // (any of 2-6, a body of the table) is put by the floor's first closed chest, made a plain large one, for its own Crosses to open: the
    // gate's split then makes P the host-less group's game's player mid-presentation.
    if (static const int by = TestEnvInt("DC_COOP_DUNTEST_CHEST_BY", 0); by >= 2 && by <= (int) kMaxPlayers) {
        for (int i = 0; i < 48; i++) {
            const DUNGEON_EVENT &e = NowDngMap->events[i];

            if (e.kind == DNG_EVENT_TREASURE_BOX && NowDngMap->boxes[e.index].closed != 0) {
                float spot[4];

                NowDngMap->boxes[e.index].kind = TREASURE_BOX_LARGE;
                NowDngMap->boxes[e.index].trap_no = TestEnvInt("DC_COOP_DUNTEST_CHEST_TRAP", 0); // (rolesslice: 5, a clown's)
                ChestSpot(e, true, spot);
                PutAt(by, spot);
                {
                    BodyScope body(PlayerSlot(by)); // (facing the chest, as a player walks up to it)
                    const float yaw = std::atan2(e.pos[0] - spot[0], e.pos[2] - spot[2]);

                    if (CurBody().chara != nullptr) {
                        CurBody().chara->frame->SetRotation(0.0f, yaw, 0.0f);
                        CurBody().heading[0] = std::sin(yaw);
                        CurBody().heading[1] = 0.0f;
                        CurBody().heading[2] = std::cos(yaw);
                    }
                }
                std::fprintf(stderr, "duntest: descend: player %d put by large chest event %d (box %d), floor %d\n", by, i, e.index, (int) UserStatus->cur_floor);
                break;
            }
        }
    }
    PutAt(g_test.who, out->pos);
    CoopWorldsTestGameFlags(); // coop-dunload: DC_WORLDS_TEST_GAME_FLAG, as a test's warp sets it (this tick is shared)
    std::fprintf(stderr, "duntest: descend: floor %d gate open, p%d put on %s (other %.0f away)\n", (int) UserStatus->cur_floor, g_test.who, out->event->name,
                 DistVector(out->pos, UserPos(Other())));
}

// coop-atlaapart: DC_COOP_DUNTEST_APART_ATLA=N (with descend): after N ticks of play apart on a floor, this copy's own player is
// (player by its role: the link is down apart) put on the floor's nearest Atla still there, once a floor; the copy's own Crosses (the test's pads) take it. From then each
// change (and every 60 ticks) "duntest: apart atla: ..." (x-atla-apart).
void ApartAtla(int floor, std::int64_t tick) {
    static const int at = TestEnvInt("DC_COOP_DUNTEST_APART_ATLA", -1);
    COOP_LOCAL_FN(test) static int       on_floor = -1;
    COOP_LOCAL_FN(test) static int       ticks = 0;
    COOP_LOCAL_FN(test) static int       event = -1;
    COOP_LOCAL_FN(test) static std::string last;
    COOP_LOCAL_FN(test) static std::int64_t last_tick = 0;

    if (at < 0) {
        return;
    }

    if (floor != on_floor || !CoopWorldsApart()) {
        on_floor = floor;
        ticks = 0;
        event = -1;
        return;
    }

    if (event < 0 && CoopPlainPlay() && ++ticks == at) {
        float best = 1.0e9f;

        for (int i = 0; i < 48; i++) {
            const DUNGEON_EVENT &e = NowDngMap->events[i];

            // (coop-r265, DC_COOP_DUNTEST_APART_ATLA_PART=1: a ball whose Atla is a Georama part, not an element)
            const int atla = e.kind == DNG_EVENT_ATRA && NowDngMap->atra[e.index].atra_no >= 0 && NowDngMap->atra[e.index].atra_no < 100
                                 ? UserStatus->atra_registry[selectMapNo][NowDngMap->atra[e.index].atra_no].id
                                 : -1;

            if (TestEnvOn("DC_COOP_DUNTEST_APART_ATLA_PART") && (atla < 0 || atla >= 0x28)) {
                continue;
            }
            if (e.kind == DNG_EVENT_ATRA && NowDngMap->atra[e.index].used != 0 && DistVector((float *) e.pos, CharaMain.pos) < best) {
                best = DistVector((float *) e.pos, CharaMain.pos);
                event = i;
            }
        }

        if (event < 0) {
            std::fprintf(stderr, "duntest: apart atla: no Atla on floor %d\n", (int) UserStatus->cur_floor);
            return;
        }

        PutAt(Mutated("apart_put_one") ? 1 : ResidentPlayer(), NowDngMap->events[event].pos); // (coop-chestcam2: the game's player, as above)
        std::fprintf(stderr, "duntest: apart atla: put player %d (chara %d) on atla event %d (ball %d), floor %d\n", coop::OwnPlayer().n(),
                     (int) UserStatus->cur_chara, event, NowDngMap->events[event].index, (int) UserStatus->cur_floor);
    }

    if (event < 0) {
        return;
    }

    char line[256];

    std::snprintf(line, sizeof line, "ball used %d event %d task %d chara %d sysmes %d dngmes %d", NowDngMap->atra[NowDngMap->events[event].index].used,
                  NowDngMap->events[event].kind, (int) gameTask, (int) UserStatus->cur_chara, SystemMesNo, (int) DngMessMan.message);

    if (line != last || tick - last_tick >= 60) {
        std::fprintf(stderr, "duntest: apart atla: tick %lld %s\n", (long long) tick, line);
        last = line;
        last_tick = tick;
    }
}

// coop-r265 test hook (DC_COOP_TEST_GEORAMA_BOARD=N, with descend): on player 1's copy, N ticks into play apart on a floor, the Georama
// board opens on this dungeon's town as the menu's board does for a town not stood in (memcard.cpp's InitMenuAtoraSelect: its own copy,
// BtEditPartsInfo, loaded from the save) and stays open; 30 ticks after the save gains a part or an element while it is open (the other
// copy's Atla applied), it closes as the menu's board closes (CommonMenuAtoraInfo->Save). Every copy, every 60 ticks apart on a floor:
// which of the town's plots the save holds obtained (a mask) and how many elements wait in its list.
void GeoramaBoardForTest(std::int64_t tick) {
    static const int at = TestEnvInt("DC_COOP_TEST_GEORAMA_BOARD", -1);
    COOP_LOCAL_FN(test) static int       ticks = 0;
    COOP_LOCAL_FN(test) static int       state = 0; // 0 waiting, 1 open, 2 closed
    COOP_LOCAL_FN(test) static int       town = -1;
    COOP_LOCAL_FN(test) static int       changed_at = -1;
    COOP_LOCAL_FN(test) static int       had = 0;
    COOP_LOCAL_FN(test) static int       requests = 0; // (coop-staleaudit: the town's request count as the board opened)
    COOP_LOCAL_FN(test) static int       chips = 0;

    if (at < 0 || SaveData == nullptr || UserStatus == nullptr || !CoopWorldsApart() || selectMapNo < 0 || selectMapNo >= 6) {
        return;
    }
    const auto mask = [](int t) {
        int m = 0;

        for (int plot = 0; plot < 24; plot++) {
            SV_EDIT_PARTS_INFO *i = SaveData->GetEditPartsInfo(t, plot);

            m |= i != nullptr && i->obtained != 0 ? 1 << plot : 0;
        }
        return m;
    };
    const auto elements = [](int t) {
        int        n = 0;
        const s16 *c = SaveData->GetElemData(t);

        for (int i = 0; c != nullptr && i < 128; i++) {
            n += c[i] >= 0 ? 1 : 0;
        }
        return n;
    };
    if (tick % 60 == 0) {
        std::fprintf(stderr, "duntest: board: tick %lld: town %d parts held %06x, elements waiting %d (player %d)\n", (long long) tick, (int) selectMapNo,
                     mask(selectMapNo), elements(selectMapNo), coop::OwnPlayer().n());
    }
    if (!NetplayHosts() || state == 2) {
        return;
    }
    if (state == 0 && CoopPlainPlay() && ++ticks >= at) {
        town = selectMapNo;
        BtEditPartsInfo.Load(town, SaveData, 1);
        CommonMenuAtoraInfo = &BtEditPartsInfo;
        MenuAtoraSel.map_no = (s16) town;
        had = mask(town);
        requests = SaveData->GetGrdData(town) != nullptr ? SaveData->GetGrdData(town)->request_count : 0;
        chips = elements(town);
        state = 1;
        std::fprintf(stderr, "duntest: board: tick %lld: player 1's Georama board opens on town %d: parts held %06x, elements waiting %d\n", (long long) tick,
                     town, had, chips);
        return;
    }
    if (state != 1) {
        return;
    }
    const int requests_now = SaveData->GetGrdData(town) != nullptr ? SaveData->GetGrdData(town)->request_count : 0;

    if (changed_at < 0 && (mask(town) != had || elements(town) != chips || requests_now != requests)) {
        changed_at = ticks;
        std::fprintf(stderr, "duntest: board: tick %lld: the save gained while the board is open: parts held %06x, elements waiting %d, requests %d\n",
                     (long long) tick, mask(town), elements(town), requests_now);
    }
    if (changed_at >= 0 && ++ticks >= changed_at + 30) {
        const int before = mask(town);

        CommonMenuAtoraInfo->Save(town, SaveData);
        state = 2;
        std::fprintf(stderr, "duntest: board: tick %lld: the board closed on town %d: parts held %06x before, %06x after, requests %d before, %d after\n",
                     (long long) tick, town, before, mask(town), requests_now,
                     SaveData->GetGrdData(town) != nullptr ? (int) SaveData->GetGrdData(town)->request_count : 0);
    }
}

// coop-clownchest (rc4 owed: a clown chest opened apart reaching the other copy at the merge): DC_COOP_DUNTEST_APART_PIERO=N (with
// descend): on every floor past the first, each copy marks the floor's first chest (the lowest box slot in use, the
// same on every copy: the layout is the floor's shared seed). After N ticks of play apart there, the user's copy alone (its own
// player, -Who) makes it a clown's chest (large, trap 5) and puts its player on it; its own Crosses (the test's pads) open it.
// Every copy, from the floor's first tick: "duntest: apart piero: ..." on each change of that chest (and every 60 ticks), so a
// test reads the chest on the other copy after the merge.
void ApartPiero(int floor, std::int64_t tick) {
    static const int at = TestEnvInt("DC_COOP_DUNTEST_APART_PIERO", -1);
    COOP_LOCAL_FN(test) static int       on_floor = -1;
    COOP_LOCAL_FN(test) static int       ticks = 0;
    COOP_LOCAL_FN(test) static int       index = -1;
    COOP_LOCAL_FN(test) static bool      put = false;
    COOP_LOCAL_FN(test) static std::string last;
    COOP_LOCAL_FN(test) static std::int64_t last_tick = 0;

    if (at < 0 || UserStatus->cur_floor < 1) {
        return;
    }

    if (floor != on_floor) {
        if (!CoopPlainPlay()) {
            return;
        }
        on_floor = floor;
        ticks = 0;
        put = false;
        index = -1;

        // (the lowest box slot in use, shut or not: a follower that took the user's state at its arrival sees it opened)
        for (int b = 0; b < (int) std::size(NowDngMap->boxes) && index < 0; b++) {
            if (NowDngMap->boxes[b].used != 0) {
                index = b;
            }
        }

        std::fprintf(stderr, "duntest: apart piero: floor %d: the first chest is box %d, player %d's copy\n", (int) UserStatus->cur_floor, index,
                     coop::OwnPlayer().n());
    }

    if (index < 0) {
        return;
    }

    // Its map event (gone once it is opened: -1)
    int event = -1;

    for (int i = 0; i < 48 && event < 0; i++) {
        if (NowDngMap->events[i].kind == DNG_EVENT_TREASURE_BOX && NowDngMap->events[i].index == index) {
            event = i;
        }
    }

    TREASURE_BOX &box = NowDngMap->boxes[index];

    if (!put && CoopWorldsApart() && coop::OwnPlayer().n() == g_test.who && CoopPlainPlay() && ++ticks == at && event >= 0 && box.closed != 0) {
        // coop-bigchestp2: DC_COOP_DUNTEST_APART_TRAP=0 makes it a plain large chest instead (retail's BOX_BIG task, no prompt), and
        // DC_COOP_DUNTEST_APART_ITEM=N puts item N in it (x-bigchest-apart: Jep's 11-15 Baselard, 259).
        static const int trap = TestEnvInt("DC_COOP_DUNTEST_APART_TRAP", 5);
        static const int item = TestEnvInt("DC_COOP_DUNTEST_APART_ITEM", -1);

        put = true;
        box.kind = TREASURE_BOX_LARGE;
        box.trap_no = (decltype(box.trap_no)) trap;
        if (item > 0) {
            box.item_no = (decltype(box.item_no)) item;
        }
        const DUNGEON_EVENT &chest = NowDngMap->events[event];
        float                spot[4];
        const int            ring = ChestSpot(chest, trap == 0, spot);

        // (coop-chestarrive: the game's player, as ApartAtla's: player 1's slot put nobody on a copy apart whose game's player is
        // player 2's own)
        PutAt(ResidentPlayer(), spot);
        std::fprintf(stderr, "duntest: apart piero: put player %d on %s chest event %d (box %d), floor %d, item %d (spot %d, reach %.0f)\n", coop::OwnPlayer().n(),
                     trap == 5 ? "clown" : trap == 0 ? "large" : "trapped", event, index, (int) UserStatus->cur_floor, (int) box.item_no, ring,
                     chest.radius);
        // coop-bagoverflow (x-clown-apart -Full): DC_COOP_DUNTEST_FULL=1 fills its player's bag (the game's pack on its own copy
        // apart: her bag there, SwapBags) with bread first
        if (TestEnvInt("DC_COOP_DUNTEST_FULL", 0) != 0) {
            auto *status = (CDngStatusData *) UserStatus;
            int   filled = 0;

            for (; filled < 300 && status->CheckItemGet(ITEM_BREAD) == 0; filled++) {
                status->GetItem(ITEM_BREAD, 0);
            }
            std::fprintf(stderr, "duntest: apart piero: player %d's bag filled with item %d (%d put): %s\n", coop::OwnPlayer().n(), (int) ITEM_BREAD, filled,
                         status->CheckItemGet(ITEM_BREAD) != 0 ? "full" : "FAIL not full");
        }
    }

    char line[200];

    std::snprintf(line, sizeof line, "event %d box %d used %d closed %d kind %d trap %d event kind %d apart %d", event, index, (int) box.used,
                  (int) box.closed, (int) box.kind, (int) box.trap_no, event >= 0 ? (int) NowDngMap->events[event].kind : -1, CoopWorldsApart() ? 1 : 0);

    if (line != last || tick - last_tick >= 60) {
        std::fprintf(stderr, "duntest: apart piero: tick %lld floor %d %s\n", (long long) tick, (int) UserStatus->cur_floor, line);
        last = line;
        last_tick = tick;
    }
}

// coop-openpos: DC_COOP_DUNTEST_FROM=dx,dz puts the user that far from the spot instead of on it (an approach from one
// side, inside the object's reach), and DC_COOP_DUNTEST_OTHER=dx,dz the other player that far from the spot (standing by).
void PutOffsets() {
    for (const char *name : {"DC_COOP_DUNTEST_FROM", "DC_COOP_DUNTEST_OTHER"}) {
        const char *text = TestEnv(name);
        float       dx = 0.0f;
        float       dz = 0.0f;

        if (text == nullptr || std::sscanf(text, "%f,%f", &dx, &dz) != 2) {
            continue;
        }

        int   who = std::strcmp(name, "DC_COOP_DUNTEST_FROM") == 0 ? g_test.who : Other();
        float at[4] = {g_test.spot[0] + dx, UserPos(who)[1], g_test.spot[2] + dz, 1.0f};

        PutAt(who, at);
        std::fprintf(stderr, "duntest: put p%d at (%.1f %.1f), (%.1f %.1f) from the spot\n", who, at[0], at[2], dx, dz);
    }
}

} // namespace

void DungeonTestSeed() {
    static const int seed = TestEnvInt("DC_DUNGEON_TEST_SEED", -1);

    if (seed < 0 || UserStatus == nullptr) {
        return;
    }

    PortRandSetState((unsigned int) seed + (unsigned int) UserStatus->cur_floor);
    std::fprintf(stderr, "duntest: floor %d built from the test seed %d\n", UserStatus->cur_floor, seed);
}

// coop-router (playtest items 16 and 21: "p2 attack a bat while p1 was opening atla"): DC_COOP_DUNTEST_WAKE=D: once the
// user is placed at the object, the floor's first sleeping monster is put D from the other player and woken, so the
// other fights while the user's presentation runs. Both copies, the same tick.
static void WakeBesideOther() {
    static const int distance = TestEnvInt("DC_COOP_DUNTEST_WAKE", 0);

    if (distance <= 0 || NowMonstorUnit == nullptr) {
        return;
    }

    for (int i = 0; i < 16; i++) {
        if (NowMonstorUnit->monster[i].state != 1 || NowMonstorUnit->monster[i].hp <= 0) {
            continue;
        }

        // DC_COOP_DUNTEST_WAKE_USER=1: beside the user instead, who is placed (the same spot every run).
        static const bool by_user = TestEnvOn("DC_COOP_DUNTEST_WAKE_USER");
        const int         whom = by_user ? g_test.who : Other();
        const float      *beside = UserPos(whom);
        float             at[4] = {beside[0] + (float) distance, beside[1], beside[2], 1.0f};

        NowMonstorUnit->chara[i][0].SetPosition(at);
        NowMonstorUnit->monster[i].state = 2;
        std::fprintf(stderr, "duntest: monster %d woken %d from p%d at (%.0f %.0f)\n", i, distance, whom, at[0], at[2]);
        return;
    }

    std::fprintf(stderr, "duntest: no sleeping monster to wake\n");
}

// coop-chestworld: player 1's first quick slot holds count of item, its model loaded as the floor's start loads them
// (BtSetActiveItemModel), and in his hand (itemNowSel, as his Left/Right pick it). Both copies, the same tick.
static void QuickSlot(int item, int count) {
    ITEM_PACK &pack = UserStatus->item_pack;

    pack.quick_item_slot[0] = (s16) item;
    pack.quick_item_qty[0] = (s16) count;
    BtSetActiveItemModel(read_buffer);
    itemNowSel = 1;
    activeItem.now = 1;
    std::fprintf(stderr, "duntest: p1 quick slot 1 holds %d of item %d\n", count, item);
}

// coop-chestworld: DC_COOP_DUNTEST_DRINK=1: as the user (player 1) is placed, a Stamina Drink in his hand (his Square drinks
// it: retail's drink, which held the world). DC_COOP_DUNTEST_REVIVE=T: at press clock T, a Revival Powder in his first
// quick slot and his life to 0, so retail's GAME_TASK_DEAD revives him (REVIVE_WAIT, then REVIVE_DONE until his Cross).
static void PlayerOneItems(std::int64_t tick, std::int64_t clock, bool placed) {
    static const bool drink = TestEnvOn("DC_COOP_DUNTEST_DRINK");
    static const int  revive_at = TestEnvInt("DC_COOP_DUNTEST_REVIVE", -1);
    bool             &revived = Steps().revived;
    // (coop-warmconvert, WS7: once a job on a warm pair, as once a fresh copy; trace_once_kept twin: once a process)
    COOP_TEST_TRACE_RESET(revived, false);

    if (g_test.who != 1 || UserStatus == nullptr) {
        return;
    }
    if (drink && placed) {
        QuickSlot(ITEM_STAMINA_DRINK, 3);
    }
    // His action, each tick it changes (3: drinking; a drink's length is its motion's, in no table), with his life then.
    COOP_LOCAL_FN(test) static int last_act = -1;

    if (drink && BtActStatus.action_on != last_act) {
        last_act = BtActStatus.action_on;
        std::fprintf(stderr, "duntest: p1 act %d at tick %lld clock %lld life %d\n", last_act, (long long) tick, (long long) clock,
                     (int) UserStatus->hp[UserStatus->cur_chara]);
    }
    if (revive_at >= 0 && !revived && clock >= revive_at && CoopPlainPlay()) {
        revived = true;
        QuickSlot(ITEM_REVIVAL_POWDER, 1);
        UserStatus->hp[UserStatus->cur_chara] = 0;
        std::fprintf(stderr, "duntest: p1 knocked out at clock %lld with a Revival Powder\n", (long long) clock);
    }
}

// coop-chestworld: with DC_COOP_DUNTEST_WAKE, every 10 ticks of the link once placed, each awake monster's place, life and
// motion, the holds, the game's task, player 1's action and whether his menu is open (co-op's beside the world, or retail's
// BT_GAME_MODE_BATTLE_MENU) ("duntest: monsters tick L clock C hold H task K act A menu M: i (x z) hp N motion M; ..."):
// whether the world ran.
static void MonsterLines(std::int64_t tick, std::int64_t clock) {
    static const int distance = TestEnvInt("DC_COOP_DUNTEST_WAKE", 0);

    if (distance <= 0 || NowMonstorUnit == nullptr || !Steps().put || tick % 10 != 0) {
        return;
    }

    std::string line;
    char        part[96];

    for (int i = 0; i < 16; i++) {
        if (NowMonstorUnit->monster[i].state != 2) {
            continue;
        }

        const float *pos = NowMonstorUnit->chara[i][0].pos;

        std::snprintf(part, sizeof part, "%d (%.1f %.1f) hp %d motion %d; ", i, pos[0], pos[2], (int) NowMonstorUnit->monster[i].hp,
                      (int) NowMonstorUnit->chara[i][0].motion_no);
        line += part;
    }

    const int menu = FullMenuOpenFor(1) || BtGameModeFlag == BT_GAME_MODE_BATTLE_MENU ? 1 : 0;

    std::fprintf(stderr, "duntest: monsters tick %lld clock %lld hold %d task %d act %d menu %d: %s\n", (long long) tick, (long long) clock,
                 (int) CMonUnitHold, (int) gameTask, (int) BtActStatus.action_on, menu, line.c_str());
}

// coop-soakfix3 (DC_COOP_DUNTEST_ALONE=1, tests/test_fixture_join.py::test_host_sits): a host alone, not linked (no press clock, no
// partner), is put on DC_COOP_DUNTEST's object as player 1 once, on the first play frame after his fixture's load; his own input
// script then uses it, before a joiner starts. Says "duntest: alone: ...".
void DunTestAloneFrame() {
    static const bool alone = TestEnvOn("DC_COOP_DUNTEST_ALONE");
    COOP_LOCAL_FN(test) static bool       done = false;
    const char       *object = TestEnv("DC_COOP_DUNTEST");

    if (!alone || done || object == nullptr || NetplayPartnerLinked() || !NetplayStateFileLoaded() || mode != GAME_MODE_DUNGEON ||
        !CoopPlainPlay() || NowDngMap == nullptr || NowEventMan == nullptr || UserStatus == nullptr || RandomItem == nullptr) {
        return;
    }
    // coop-six wave 4 (the load measurement's single-player baseline): descend alone: its gate after DC_COOP_DUNTEST_WAIT ticks of
    // play, each floor (Descend, as an apart copy takes it), the floor menu's pick the script's own Cross. Not once: every frame.
    if (std::strcmp(object, "descend") == 0) {
        g_test.object = object;
        g_test.who = 1;
        Descend(selectMapNo * 256 + UserStatus->cur_floor);
        return;
    }
    done = true;
    g_test.object = object;
    g_test.who = 1;
    Steps().floor = selectMapNo * 256 + UserStatus->cur_floor;
    Steps().put = true;
    // revive: a Revival Powder in his first active slot and his life to nothing, so the game's own knockout finds it
    // (GAME_TASK_DEAD -> REVIVE_WAIT -> REVIVE_DONE, its message till his Cross).
    if (g_test.object == "revive") {
        CDngStatusData *status = (CDngStatusData *) UserStatus;

        status->item_pack.quick_item_slot[0] = ITEM_REVIVAL_POWDER;
        status->item_pack.quick_item_qty[0] = 1;
        UserStatus->hp[UserStatus->cur_chara] = 0;
        std::fprintf(stderr, "duntest: alone: p1 knocked out with a Revival Powder in his first active slot\n");
        return;
    }
    const bool placed = Place();

    CoopWorldsTestGameFlags(); // coop-dunload: DC_WORLDS_TEST_GAME_FLAG, as a test's warp sets it (9: Matataki's first visit seen)
    std::fprintf(stderr, "duntest: alone: p1 on %s: %s\n", object, placed ? "placed" : "FAIL not placed");
}

// coop-desync1116: DC_COOP_TEST_FRAME_CACHE=1: each tick, the world matrices the player's draw left cached on his body's and his
// weapon's frames (CFrame::GetLWMatrix's cache, which the tick reads: Xiao's shot start, a weapon's hit points), summed: each valid
// frame's matrix and how many are valid ("duntest: frame cache tick T body S/N weapon S/N"). Read as cached, never made: a read
// that made one would pose the frame itself. Alike on every copy, whether or not its screen draws him.
static std::uint32_t FrameCacheSum(CFrame *frame, int *valid) {
    std::uint32_t sum = 2166136261u;

    for (CFrame *at = frame; at != nullptr;) {
        if (at->world_valid) {
            const auto *bytes = reinterpret_cast<const unsigned char *>(at->world);

            for (std::size_t b = 0; b < sizeof at->world; b++) {
                sum = (sum ^ bytes[b]) * 16777619u;
            }
            (*valid)++;
        }
        // (depth first: the child, else the next brother up the tree)
        if (at->child != nullptr) {
            at = at->child;
            continue;
        }
        while (at != nullptr && at != frame && at->brother == nullptr) {
            at = at->parent;
        }
        at = at == nullptr || at == frame ? nullptr : at->brother;
    }
    return sum;
}

static void FrameCacheLine(std::int64_t tick) {
    static const bool on = TestEnvOn("DC_COOP_TEST_FRAME_CACHE");

    if (!on || !Steps().put || CharaMain.frame == nullptr) {
        return;
    }

    int                 body_valid = 0;
    int                 weapon_valid = 0;
    const std::uint32_t body = FrameCacheSum(CharaMain.frame, &body_valid);
    const std::uint32_t weapon = NowWeapon != nullptr ? FrameCacheSum(NowWeapon->frame, &weapon_valid) : 0;

    std::fprintf(stderr, "duntest: frame cache tick %lld body %08x/%d weapon %08x/%d\n", (long long) tick, body, body_valid, weapon, weapon_valid);
}

void DunTestTick(std::int64_t tick) {
    // (R3 lane D, Jep 11-28: the driver's partner reads below, the swap's and the tick line's, are player 2's body, slot 1, as always read; its user's
    // own steps open its own scope, Place's)
    BodyScope          two(PlayerSlot(TestJoinerPlayer())); // (B seat runs: the joiner's, any seat; 2 without --seat)
    static const char *object = TestEnv("DC_COOP_DUNTEST");
    COOP_LOCAL_FN(test) static int         generation = TestJobGeneration();

    // coop-serve: a persistent client's next job drives its own object (its "env" lines): read again, the driver afresh
    if (generation != TestJobGeneration()) {
        generation = TestJobGeneration();
        object = TestEnv("DC_COOP_DUNTEST");
        g_test = decltype(g_test){};
        Steps().floor = Steps().second = Steps().other_at = -1; // (the placement's steps, g_test's before coop-duntestonce)
        Steps().put = Steps().swapped = false;
    }
    // (coop-samevote, DC_COOP_DUNTEST_ON_GATE: until the gate is taken, the user and player P held where they were put, each tick, every
    // copy alike: a body's own step and the gate's walls move them)
    if (gameTask == GAME_TASK_SCRIPT_START) {
        Steps().on_gate_held = false; // (a script starts: the gate's, by the user's Cross)
    }
    if (static const int on_gate = TestEnvInt("DC_COOP_DUNTEST_ON_GATE", 0); on_gate >= 1 && Steps().on_gate_held && mode == GAME_MODE_DUNGEON) {
        PutAt(g_test.who, Steps().on_gate_user);
        PutAt(on_gate, Steps().on_gate_near); // (by its own number, as above)
    }

    if (object == nullptr || mode != GAME_MODE_DUNGEON || NowDngMap == nullptr || NowEventMan == nullptr || UserStatus == nullptr ||
        RandomItem == nullptr) {
        return;
    }

    if (g_test.object.empty()) {
        g_test.object = object;
        g_test.who = std::clamp(TestEnvPlayer("DC_COOP_DUNTEST_WHO", 2), 1, (int) kMaxPlayers); // (coop-sixlintdown: players 1-6)
        g_test.at = TestEnvInt("DC_COOP_DUNTEST_AT", 20);
        g_test.both = TestEnvOn("DC_COOP_DUNTEST_BOTH");
    }

    const int floor = selectMapNo * 256 + UserStatus->cur_floor;

    if (floor != Steps().floor && CoopPlainPlay()) {
        Steps().floor = floor;
        Steps().put = false;
        g_test.event = g_test.box = -1;
        g_test.target = nullptr;
        g_test.check = -1;
        FloorLines();
    }

    // coop-resyncblack (x-gate-flow -Returns): DC_COOP_DUNTEST_EACH_EPOCH=N: the user is placed again at each new press clock (a
    // catch-up's lockstep after a merge), on both copies alike, so its presses use the object again (the gate after each return),
    // N placements in all.
    if (static const int each_epoch = TestEnvInt("DC_COOP_DUNTEST_EACH_EPOCH", 0); each_epoch > 0) {
        int &seen_epoch = Steps().seen_epoch;
        int &again = Steps().again;

        if (NetplayTestEpoch() != seen_epoch) {
            if (seen_epoch >= 0 && again < each_epoch - 1) {
                again++;
                Steps().put = false;
                std::fprintf(stderr, "duntest: a new press clock (epoch %d): the user is placed again (%d of %d)\n", NetplayTestEpoch(), again + 1, each_epoch);
            }
            seen_epoch = NetplayTestEpoch();
        }
    }

    const std::int64_t clock = NetplayTestPressClock();

    // coop-chestcam: DC_COOP_DUNTEST_APART=N (with a chest or atla object): after N ticks of play apart on a floor, the copy of
    // player DC_COOP_DUNTEST_WHO puts its own player (the game's player there: the link is down apart) on the object, once; that
    // copy's own Crosses (the test's pads) use it. Nothing before the pair is apart (no linked placement). "duntest: apart: ...".
    if (static const int apart_at = TestEnvInt("DC_COOP_DUNTEST_APART", -1); apart_at >= 0 && g_test.object != "descend") {
        COOP_LOCAL_FN(test) static int apart_ticks = 0;

        if (!Steps().put && CoopWorldsApart() && coop::OwnPlayer().n() == g_test.who && CoopPlainPlay() && ++apart_ticks == apart_at) {
            const int role = coop::OwnPlayer().n();

            Steps().put = true;
            // (the game's player on this copy. coop-chestcam2, Jep 11-28: its resident, not player 1: apart on a floor a joiner's own player
            // is the game's player (R3 S9b), so 1 put player 2's slot body by the chest and her Cross swung where she stood.
            // Twin DC_COOP_MUTATE=apart_put_one: 1, as before.)
            g_test.who = Mutated("apart_put_one") ? 1 : ResidentPlayer();
            const bool placed = Place();

            std::fprintf(stderr, "duntest: apart: player %d's copy puts its own player (chara %d) on %s, floor %d: %s\n", role,
                         (int) UserStatus->cur_chara, g_test.object.c_str(), (int) UserStatus->cur_floor, placed ? "placed" : "FAIL not placed");
        }
        return;
    }

    if (g_test.object == "descend") {
        Descend(floor);
        ApartAtla(floor, tick);
        GeoramaBoardForTest(tick); // coop-r265
        ApartPiero(floor, tick);
    } else if (!Steps().put && !Steps().swapped && TestEnvOn("DC_COOP_DUNTEST_SWAP") && clock >= g_test.at && CoopPlainPlay() &&
               CurBody().chara != nullptr && Steps().floor == floor) {
        // coop-atlaswap (Jep's 2026-11-02 playtest, Atla after a character swap): the pair swaps members first, as her Characters
        // pick and his yes do (Trade), on both copies at the same tick; the user is placed once both members are in.
        Steps().swapped = true;
        g_test.swap_player = CurBody().loaded_chara;
        g_test.swap_partner = UserStatus->cur_chara;
        const bool traded = PromptTradeForTest();

        std::fprintf(stderr, "duntest: swap at tick %lld: player %d, partner %d (%s)\n", (long long) tick, g_test.swap_player, g_test.swap_partner,
                     traded ? "traded" : "refused");
    } else if (!Steps().put && clock >= g_test.at && CoopPlainPlay() && !ScopeIsResident() && CurBody().chara != nullptr && Steps().floor == floor &&
               (!TestEnvOn("DC_COOP_DUNTEST_SWAP") ||
                (Steps().swapped && UserStatus->cur_chara == g_test.swap_player && CurBody().loaded_chara == g_test.swap_partner))) {
        Steps().put = true;

        const bool placed = Place();

        if (placed && g_test.placed_floor < 0) {
            g_test.placed_floor = floor;
        }

        if (placed && g_test.both) {
            Steps().second = (int) clock + 1;
        }
        if (placed && TestEnv("DC_COOP_DUNTEST_ALSO") != nullptr) {
            Steps().other_at = std::max((int) clock + 1, (int) TestEnvInt("DC_COOP_DUNTEST_ALSO_AT", -1)); // coop-tripwires2
        }

        // coop-b4story: DC_COOP_DUNTEST_BOX_BESIDE=1: a small box with a Bread dropped 20 beside the other player as the user is
        // placed (on both copies, as a script's _SET_IBOX drops B4's miniboss boxes), so the other has a box of its own in sight
        // through the user's opening.
        if (placed && TestEnvOn("DC_COOP_DUNTEST_BOX_BESIDE")) {
            const float  *other = UserPos(Other());
            sceVu0FVECTOR beside = {other[0] + 20.0f, other[1], other[2], 1.0f};

            std::fprintf(stderr, "duntest: a box beside p%d at (%.0f %.0f %.0f): event %d\n", Other(), beside[0], beside[1], beside[2],
                         NowDngMap->SetTreasureBox(beside, ITEM_BREAD, TREASURE_BOX_SMALL, 0));
        }

        if (placed) {
            PutOffsets();
            WakeBesideOther();
            PlayerOneItems(tick, clock, true); // coop-chestworld
        }

        if (placed && TestEnvOn("DC_COOP_DUNTEST_POISON")) {
            const int chara = BodyMember(g_test.who); // (G2 round 3: coop_members' one rule)

            UserStatus->ailments[chara] |= AILMENT_POISON;
            std::fprintf(stderr, "duntest: p%d poisoned at tick %lld (member %d)\n", g_test.who, (long long) tick, chara);
        }
        if (placed && TestEnvOn("DC_COOP_DUNTEST_SPARKS")) {
            COOP_LOCAL_FN(test) static sceVu0FVECTOR hit; // (the burst draws round it while it lasts)
            sceVu0FVECTOR        way = {0.0f, 1.0f, 1.0f, 0.0f};
            const float         *at = UserPos(g_test.who);

            hit[0] = at[0];
            hit[1] = at[1] + 10.0f;
            hit[2] = at[2];
            hit[3] = 1.0f;
            HitMark[15].Set(hit, way, HIT_MARK_HIT, 0.5f, 0.01f, 0.02f, 1.0f, 32, at[1]);
            HitPointMark[15].Set(hit);
            CWeaponElFx[3].Set(&hit, hit, 60.0f, WEAPON_ELEMENT_THUNDER, 12.0f);
            std::fprintf(stderr, "duntest: a hit's sparks at (%.0f %.0f %.0f), tick %lld\n", hit[0], hit[1], hit[2], (long long) tick);
        }
    }

    // coop-p2prompt: DC_COOP_DUNTEST_QUIT=N: N link ticks after the object's own state first differs from the placement's (or the
    // play starts on another floor), this copy quits, so a test ends once its result is decided.
    static const int quit = TestEnvInt("DC_COOP_DUNTEST_QUIT", -1);

    // (coop-fx51a: the decision is said whether or not the copy quits on it, so a job on a running pair (DC_QA_SERVE) can end
    // on it without quitting the copy, which serves the next job)
    if (g_test.placed_floor >= 0) {
        if (g_test.decided < 0 && (Steps().floor != g_test.placed_floor || (!g_test.object_first.empty() && g_test.object_now != g_test.object_first))) {
            g_test.decided = tick;
            std::fprintf(stderr, "duntest: decided at tick %lld: %s -> %s (floor %d)\n", (long long) tick, g_test.object_first.c_str(),
                         g_test.object_now.c_str(), floor);
        }
    }
    if (quit >= 0 && g_test.placed_floor >= 0) {
        COOP_LOCAL_FN(test) static bool quit_sent = false;
        // (coop-warmconvert, WS7: once a job on a warm pair, as once a fresh copy; trace_once_kept twin: once a process)
        COOP_TEST_TRACE_RESET(quit_sent, false);

        if (g_test.decided >= 0 && tick >= g_test.decided + quit && !quit_sent) {
            quit_sent = true;
            // (coop-warmconvert: a warm pair's copy (DC_QA_SERVE) serves the next job: the job ends here, the copy runs on)
            if (TestEnv("DC_QA_SERVE") != nullptr) {
                std::fprintf(stderr, "duntest: %d ticks after the decision: the job's run is over\n", quit);
            } else {
                SDL_Event event{};

                event.type = SDL_EVENT_QUIT;
                SDL_PushEvent(&event);
                std::fprintf(stderr, "duntest: quits %d ticks after the decision\n", quit);
            }
        }
    }

    Kept(clock);
    MonsterLines(tick, clock); // coop-chestworld
    FrameCacheLine(tick); // coop-desync1116
    if (Steps().put) {
        PlayerOneItems(tick, clock, false); // coop-chestworld
    }
    if (Steps().other_at >= 0 && clock >= Steps().other_at && CoopPlainPlay()) {
        const DunTest kept = g_test;

        g_test.object = TestEnv("DC_COOP_DUNTEST_ALSO");
        g_test.who = Other(); // (the other's object, DC_COOP_DUNTEST_ALSO)
        const bool placed = Place();

        std::fprintf(stderr, "duntest: other p%d at %s: %s\n", g_test.who, g_test.object.c_str(), placed ? "placed" : "none on the floor");
        g_test = kept;
        Steps().other_at = -1;
    }

    if (static int again = TestEnvInt("DC_COOP_DUNTEST_AGAIN", -1); again >= 0 && clock >= again && CoopPlainPlay()) {
        again = -1;
        const bool placed = Place();

        std::fprintf(stderr, "duntest: again p%d at %s: %s\n", g_test.who, g_test.object.c_str(), placed ? "placed" : "none on the floor");
    }

    if (Steps().second >= 0 && clock >= Steps().second) {
        Steps().second = -1;
        PutAt(Other(), g_test.spot);
        std::fprintf(stderr, "duntest: put p%d on the same spot\n", Other());
    }

    if (Steps().floor != floor) {
        return;
    }

    const std::string now = State();

    if (Steps().put && g_test.object_first.empty() && floor == g_test.placed_floor) {
        g_test.object_first = g_test.object_now;
    }

    if (now != g_test.last || tick - g_test.last_tick >= 20) {
        std::fprintf(stderr, "duntest: tick %lld clock %lld p1 (%.0f %.0f) p%d (%.0f %.0f) %s\n", (long long) tick, (long long) clock, CharaMain.pos[0],
                     CharaMain.pos[2], TestJoinerPlayer(), ScopeIsResident() ? CharaMain.pos[0] : CurBody().pos[0], ScopeIsResident() ? CharaMain.pos[2] : CurBody().pos[2],
                     now.c_str()); // (R3 S11: the pair partner the game's player: its place the globals')
        g_test.last = now;
        g_test.last_tick = tick;
    }
}

} // namespace coop
